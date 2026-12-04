#include <network/tcp_server.h>
#include "application/server_runtime.h"
#include "network/connection.h"
#include "network/io_context.h"

#include <liburing.h>

#include <cerrno>
#include <cstring>
#include <iostream>
#include <algorithm>
#include <string_view>
#include <netinet/in.h>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>

namespace server {
    namespace {
        constexpr std::size_t maximumOutgoingBytes = 64 * 1024;
    }

    struct TcpServer::Operation {
        enum class Type { Accept, Receive, Send };

        Type type;
        std::shared_ptr<Connection> connection{};
        bool submitted = false;
    };

    TcpServer::TcpServer(std::uint16_t port, bool bindAllInterfaces)
        : requestedPort(port), bindAllInterfaces(bindAllInterfaces),
          runtime(std::make_unique<ServerRuntime>(
              [this](ConnectionId id, std::string message) {
                  const auto it = connections.find(id);
                  if (it != connections.end()) {
                      const auto connection = it->second;
                      enqueueMessage(*connection, std::move(message));
                  }
              },
              [this](ConnectionId id) { return connections.at(id)->peerAddress; },
              [this](ConnectionId id) { finishClose(id); })) {}

    TcpServer::~TcpServer() {
        closeServer();
        cleanup();
    }

    int TcpServer::start() {
        submissionFailed = false;
        io = std::make_unique<IoContext>();
        int result = io->initialize();
        ring = io->get();
        if (result < 0) {
            std::cerr << "Failed to initialize io_uring: " << std::strerror(-result) << '\n';
            io.reset();
            ring = nullptr;
            return -1;
        }

        serverSocket.reset(socket(AF_INET, SOCK_STREAM, 0));
        if (serverSocket.get() < 0) {
            std::cerr << "Failed to create socket: " << std::strerror(errno) << '\n';
            cleanup();
            return -1;
        }

        int reuseAddress = 1;
        setsockopt(serverSocket.get(), SOL_SOCKET, SO_REUSEADDR,
                   &reuseAddress, sizeof(reuseAddress));

        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(
            bindAllInterfaces ? INADDR_ANY : INADDR_LOOPBACK);
        address.sin_port = htons(requestedPort);

        if (bind(serverSocket.get(), reinterpret_cast<sockaddr*>(&address),
                 sizeof(address)) < 0 || listen(serverSocket.get(), 2) < 0) {
            std::cerr << "Failed to bind/listen: " << std::strerror(errno) << '\n';
            cleanup();
            return -1;
        }

        socklen_t addressLength = sizeof(address);
        if (getsockname(serverSocket.get(), reinterpret_cast<sockaddr*>(&address),
                        &addressLength) < 0) {
            std::cerr << "Failed to read server port: " << std::strerror(errno) << '\n';
            cleanup();
            return -1;
        }

        boundPort = ntohs(address.sin_port);
        running = true;
        std::cout << "io_uring server listening on 127.0.0.1:" << boundPort << '\n';

        if (!runtime->media.start()) {
            cleanup();
            return -1;
        }

        if (queueAccept() < 0) {
            cleanup();
            return -1;
        }

        while (running) {
            io_uring_cqe* completion = nullptr;
            __kernel_timespec timeout{0, 50'000'000};
            int waitResult = io_uring_wait_cqe_timeout(ring, &completion, &timeout);
            if (waitResult == -ETIME || waitResult == -EINTR) {
                continue;
            }
            if (waitResult < 0) {
                if (running) {
                    std::cerr << "io_uring wait failed: "
                              << std::strerror(-waitResult) << '\n';
                }
                break;
            }

            auto* operation = static_cast<Operation*>(io_uring_cqe_get_data(completion));
            int completionResult = completion->res;
            io_uring_cqe_seen(ring, completion);
            processCompletion(operation, completionResult);
        }

        cleanup();
        return 0;
    }

    int TcpServer::queueAccept() {
        if (submissionFailed) return -EIO;
        io_uring_sqe* submission = io_uring_get_sqe(ring);
        if (submission == nullptr) {
            return -ENOSPC;
        }

        auto* operation = new Operation{Operation::Type::Accept};
        pendingOperations.emplace(operation, std::unique_ptr<Operation>(operation));
        io_uring_prep_accept(submission, serverSocket.get(), nullptr, nullptr, 0);
        io_uring_sqe_set_data(submission, operation);
        return submit(*operation);
    }

    int TcpServer::queueReceive(Connection& connection) {
        if (submissionFailed) return -EIO;
        io_uring_sqe* submission = io_uring_get_sqe(ring);
        if (submission == nullptr) {
            return -ENOSPC;
        }

        auto* operation = new Operation{Operation::Type::Receive, connections.at(connection.id)};
        pendingOperations.emplace(operation, std::unique_ptr<Operation>(operation));
        ++connection.outstandingOperations;
        io_uring_prep_recv(submission, connection.socket.get(), connection.buffer,
                           sizeof(connection.buffer), 0);
        io_uring_sqe_set_data(submission, operation);
        return submit(*operation);
    }

    int TcpServer::queueSend(Connection& connection) {
        if (submissionFailed) return -EIO;
        if (connection.outgoing.empty()) {
            connection.sendInFlight = false;
            return 0;
        }

        io_uring_sqe* submission = io_uring_get_sqe(ring);
        if (submission == nullptr) {
            return -ENOSPC;
        }

        auto* operation = new Operation{Operation::Type::Send, connections.at(connection.id)};
        pendingOperations.emplace(operation, std::unique_ptr<Operation>(operation));
        ++connection.outstandingOperations;
        connection.sendInFlight = true;
        const std::string& message = connection.outgoing.front();
        io_uring_prep_send(submission, connection.socket.get(),
                           message.data() + connection.sendOffset,
                           message.size() - connection.sendOffset, 0);
        io_uring_sqe_set_data(submission, operation);
        return submit(*operation);
    }

    int TcpServer::submit(Operation& operation) {
        // No SQPOLL, batching or linked requests: each call publishes one SQE.
        // Once submission fails, never submit another SQE on this ring. This
        // keeps a failed-but-published entry from becoming live unexpectedly.
        const int result = io_uring_submit(ring);
        operation.submitted = result > 0;
        if (result <= 0) {
            submissionFailed = true;
            running = false;
            return result < 0 ? result : -EIO;
        }
        return 0;
    }

    void TcpServer::drainOperations() {
        // All socket directions, including the listener, have been shut down.
        // Drain their terminal completions before releasing their buffers. This
        // also closes accepted descriptors whose CQEs raced with shutdown.
        while (std::any_of(pendingOperations.begin(), pendingOperations.end(),
                           [](const auto& entry) { return entry.second->submitted; })) {
            io_uring_cqe* completion = nullptr;
            // Unlike the timeout helper on older kernels, this wait never
            // needs to publish an internal timeout SQE after submit failure.
            const int result = io_uring_wait_cqe(ring, &completion);
            if (result < 0) {
                // EINTR/timeout and a transient wait failure do not make a
                // live buffer safe to free. Continue waiting for terminal CQEs.
                if (result != -ETIME && result != -EINTR) std::this_thread::yield();
                continue;
            }
            auto* operation = static_cast<Operation*>(io_uring_cqe_get_data(completion));
            const int operationResult = completion->res;
            io_uring_cqe_seen(ring, completion);
            const auto found = pendingOperations.find(operation);
            if (found == pendingOperations.end()) continue;
            if (operation->type == Operation::Type::Accept && operationResult >= 0)
                ::close(operationResult);
            if (operation->connection) --operation->connection->outstandingOperations;
            pendingOperations.erase(found);
        }
    }

    void TcpServer::processCompletion(Operation* operation, int result) {
        if (operation == nullptr) {
            return;
        }

        auto ownedOperation = std::move(pendingOperations.at(operation));
        pendingOperations.erase(operation);

        if (operation->type == Operation::Type::Accept) {
            ownedOperation.reset();
            if (result >= 0) {
                sockaddr_in peer{};
                socklen_t peerLength = sizeof(peer);
                if (getpeername(result, reinterpret_cast<sockaddr*>(&peer),
                                &peerLength) < 0) {
                    close(result);
                    return;
                }
                auto connection = std::make_shared<Connection>(
                    result, peer, nextConnectionId++);
                const auto socket = connection->id;
                {
                    std::lock_guard lock(connectionsMutex);
                    connections.emplace(socket, connection);
                    std::cout << "Client connected; active connections: "
                              << connections.size() << '\n';
                }
                runtime->application.connected(connection->id);
                Connection* accepted = nullptr;
                {
                    std::lock_guard lock(connectionsMutex);
                    auto it = connections.find(socket);
                    if (it != connections.end()) {
                        accepted = it->second.get();
                    }
                }
                if (accepted == nullptr || queueReceive(*accepted) < 0) {
                    closeConnection(socket);
                }
            }
            if (running && queueAccept() < 0) {
                running = false;
            }
            return;
        }

        auto connection = operation->connection;
        Operation::Type type = operation->type;
        if (connection != nullptr) {
            --connection->outstandingOperations;
        }
        ownedOperation.reset();

        if (connection == nullptr) {
            return;
        }

        if (connection->closing || result <= 0) {
            closeConnection(connection->id);
            return;
        }

        if (type == Operation::Type::Receive) {
            if (!handleReceived(*connection, static_cast<std::size_t>(result))) {
                closeConnection(connection->id);
            } else if (!connection->closing && queueReceive(*connection) < 0) {
                closeConnection(connection->id);
            }
        } else {
            connection->sendOffset += static_cast<std::size_t>(result);
            if (connection->sendOffset < connection->outgoing.front().size()) {
                if (queueSend(*connection) < 0) {
                    closeConnection(connection->id);
                }
            } else {
                connection->outgoingBytes -= connection->outgoing.front().size();
                connection->outgoing.pop_front();
                connection->sendOffset = 0;
                connection->sendInFlight = false;
                if (!connection->outgoing.empty()) {
                    if (queueSend(*connection) < 0) {
                        closeConnection(connection->id);
                    }
                }
            }
        }
    }

    bool TcpServer::handleReceived(Connection& connection, std::size_t size) {
        try {
            const auto frames = connection.parser.push(
                std::string_view(connection.buffer, size));

            for (const std::string& frame : frames) {
                if (connection.closing || !runtime->application.frame(connection.id, frame)) {
                    return false;
                }
            }
        } catch (const std::length_error&) {
            return false;
        }
        return true;
    }

    void TcpServer::enqueueMessage(Connection& connection, std::string message) {
        if (connection.closing) {
            return;
        }
        if (message.size() > maximumOutgoingBytes - connection.outgoingBytes) {
            closeConnection(connection.id);
            return;
        }
        connection.outgoingBytes += message.size();
        connection.outgoing.push_back(std::move(message));
        if (!connection.sendInFlight && queueSend(connection) < 0) {
            closeConnection(connection.id);
        }
    }

    void TcpServer::closeConnection(std::uint64_t id) {
        std::shared_ptr<Connection> connection;
        bool disconnected = false;
        {
            std::lock_guard lock(connectionsMutex);
            const auto it = connections.find(id);
            if (it == connections.end()) return;
            connection = it->second;
            if (!connection->closing) {
                connection->closing = true;
                disconnected = true;
            }
        }
        // Synchronous delivery can recursively disconnect other recipients.
        // Never hold the transport registry lock while entering application code.
        if (disconnected) runtime->application.disconnected(id);
        finishClose(id);
    }

    void TcpServer::finishClose(std::uint64_t id) {
        std::lock_guard lock(connectionsMutex);
        const auto it = connections.find(id);
        if (it == connections.end()) return;
        auto& connection = *it->second;
        if (connection.socket.get() >= 0) {
            shutdown(connection.socket.get(), SHUT_RDWR);
            connection.socket.reset();
        }
        // Media revocation precedes this observable count/EOF barrier. The
        // application emits CloseTransport before notifying remaining watchers.
        if (connection.outstandingOperations == 0) {
            std::cout << "Client disconnected; active connections: "
                      << connections.size() - 1 << '\n';
            connections.erase(it);
        }
    }

    void TcpServer::closeServer() {
        running = false;
    }

    void TcpServer::cleanup() {
        running = false;
        runtime->media.stop();
        runtime->application.clear();
        {
            std::lock_guard lock(connectionsMutex);
            for (const auto& [id, connection] : connections) {
                if (!connection->closing) {
                    connection->closing = true;
                    shutdown(connection->socket.get(), SHUT_RDWR);
                    connection->socket.reset();
                }
            }
        }
        if (serverSocket.get() >= 0) {
            shutdown(serverSocket.get(), SHUT_RDWR);
            serverSocket.reset();
        }
        if (ring != nullptr) {
            drainOperations();
            io.reset();
            ring = nullptr;
        }
        pendingOperations.clear();
        std::lock_guard lock(connectionsMutex);
        connections.clear();
    }

    std::uint16_t TcpServer::port() const {
        return boundPort.load();
    }

    std::uint16_t TcpServer::mediaPort() const {
        return runtime->media.audioPort();
    }

    std::uint16_t TcpServer::videoMediaPort() const {
        return runtime->media.videoPort();
    }

    std::size_t TcpServer::activeConnectionCount() const {
        std::lock_guard lock(connectionsMutex);
        return connections.size();
    }
} // namespace server
