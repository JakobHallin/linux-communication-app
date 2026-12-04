#ifndef INCLUDE_TCP_SERVER_H
#define INCLUDE_TCP_SERVER_H

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>

#include "network/unique_fd.h"

struct io_uring;

namespace server {
    struct Connection;
    class IoContext;
    struct ServerRuntime;
    class TcpServer {
    public:
        explicit TcpServer(std::uint16_t port = 8080,
                           bool bindAllInterfaces = false);
        ~TcpServer();
        TcpServer(const TcpServer&) = delete;
        TcpServer& operator=(const TcpServer&) = delete;

        int start();
        void closeServer();
        std::uint16_t port() const;
        std::uint16_t mediaPort() const;
        std::uint16_t videoMediaPort() const;
        std::size_t activeConnectionCount() const;

    private:
        struct Operation;

        int queueAccept();
        int queueReceive(Connection& connection);
        int queueSend(Connection& connection);
        void closeConnection(std::uint64_t socket);
        void finishClose(std::uint64_t connection);
        bool handleReceived(Connection& connection, std::size_t size);
        void enqueueMessage(Connection& connection, std::string message);
        void processCompletion(Operation* operation, int result);
        int submit(Operation& operation);
        void drainOperations();
        void cleanup();

        UniqueFd serverSocket;
        std::uint16_t requestedPort;
        bool bindAllInterfaces;
        std::atomic<std::uint16_t> boundPort{0};
        std::uint64_t nextConnectionId = 1;
        std::atomic<bool> running{false};
        bool submissionFailed = false;
        std::unique_ptr<IoContext> io;
        io_uring* ring = nullptr; // borrowed from io
        std::unordered_map<std::uint64_t, std::shared_ptr<Connection>> connections;
        std::unordered_map<Operation*, std::unique_ptr<Operation>> pendingOperations;
        mutable std::mutex connectionsMutex;
        std::unique_ptr<ServerRuntime> runtime;
    };
} // namespace server

#endif // INCLUDE_TCP_SERVER_H
