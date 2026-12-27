/**
 * @file packetStream.hpp
 * @author Ryan Butler
 * @brief Defines the packet stream interface between the simulator and the logger. 
 * @date 2026-11-29
 * 
 * @copyright Copyright (c) 2026
 * 
 */

#pragma once

#include <cstddef>
#include <expected>
#include <future>
#include <memory>
#include <string>
#include <vector>

#include "dataPacket.hpp"
#include "logger.hpp"
#include "dataStructures/threadsafeQueue.hpp"

/**
 * @brief Streams data packets to a logger on a background thread. 
 *
 * @details This is the main interface between the logging and the simulation. 
 * The main simulation calls send() to enqueue packets regardless of the data or type.
 * A background thread, started in the constructor, pops packets from the queue and moves
 * each one to the logger, which dispatches it by packet type (via reflection annotation).
 * Call completeStream() to flush the queue, stop the background thread, and collect any errors.
 * completeStream() is not called by the destructor. 
 */
class PacketStream {


    ThreadsafeQueue<DataPacket::ptr> queue_;  ///< Packets waiting to be logged.
    std::unique_ptr<CarLogger> logger_;       ///< Logger that writes data packets to the correct sinks. When the packet stream is created, it takes ownership of the logger
    std::future<std::expected<void, std::string>> streamResult_; ///< Result of run(). Note that this is initialized when launching the streaming thread


    /**
     * @brief Blocks until a packet is available and returns it.
     *
     * @return The next packet from the queue.
     */
    DataPacket::ptr getPacket();

    /**
     * @brief Streaming run function. Reads data from the queue and the logger
     *        dispatches it appropriately.
     *
     * Runs on the background thread until an end-of-data message is sent by completeStream()
     *
     * @return Nothing on success, or a string with each failure message on exit.
     */
    std::expected<void, std::string> run();

public:
    /**
     * @brief Constructs the stream and starts the background streaming thread.
     *
     * @param n       Capacity of the packet queue (send() blocks while it is full).
     * @param logger  Logger that receives the packets. The stream takes ownership of the logger
     *
     * @note The streaming thread starts immediately after initialization
     */
    PacketStream(std::size_t n, std::unique_ptr<CarLogger> logger);

    /**
     * @brief Returns ownership of the logger to the caller.
     *
     * @return The logger passed to the constructor.
     *
     * @warning Only call this after completeStream() has returned. While the
     *          streaming thread is running it is still using the logger.
     */
    std::unique_ptr<CarLogger> logger() { return std::move(logger_); }

    /**
     * @brief Wraps a vector of data in a packet and queues it for logging.
     *
     * @note Blocks if the queue is full.
     *
     * @tparam T   Element type of the data.
     * @param data Data to send. It is moved into the packet.
     */
    template <typename T>
    void send(std::vector<T>&& data) {
        DataPacket::ptr pkt = std::make_unique<CarDataPacket<T>>(std::move(data));
        queue_.wait_and_push(std::move(pkt));
    }

    /**
     * @brief Waits for all queued data to be logged and stops the stream.
     *
     * Queues an end-of-data packet, then blocks until the streaming thread has
     * processed everything up to and including it.
     *
     * @return Nothing on success, or a string containing each failure message
     *         reported by the logger.
     *
     * @note Call this once. A second call throws std::future_error because the
     *       result has already been retrieved.
     */
    std::expected<void, std::string> completeStream();

};
