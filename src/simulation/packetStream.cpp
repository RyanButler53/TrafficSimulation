/**
 * @file packetStream.cpp
 * @author Ryan Butler
 * @brief Implements the Packet Stream dlass. 
 * @version 0.1
 * @date 2026-11-29
 * 
 * @copyright Copyright (c) 2026
 * 
 */

#include "sim/packetStream.hpp"
 
#include <sstream>
 
PacketStream::PacketStream(std::size_t n, std::unique_ptr<CarLogger> logger)
    : queue_{n},
      logger_{std::move(logger)},
      streamResult_{std::async(std::launch::async, [this]() { return run(); })} {}
 
DataPacket::ptr PacketStream::getPacket() {
    auto pkt = queue_.wait_and_pop();
    return std::move(*pkt);
}
 
std::expected<void, std::string> PacketStream::run() {
    PacketType messageType = PacketType::NO_DATA;
    std::expected<void, std::string> writeResult;
    std::stringstream errorMsgs;
 
    while (messageType != PacketType::END_OF_DATA) {
        DataPacket::ptr packet = getPacket();
        messageType = packet->packetType();
        writeResult = logger_->logPacket(std::move(packet));
 
        if (!writeResult.has_value()) {
            errorMsgs << writeResult.error() << "\n";
        }
    }
 
    std::string errMsg = errorMsgs.str();
    return errMsg.empty() ? std::expected<void, std::string>() : std::unexpected(errMsg);
}
 
std::expected<void, std::string> PacketStream::completeStream() {
    queue_.wait_and_push(std::make_unique<EndOfData>());
    return streamResult_.get();
}
