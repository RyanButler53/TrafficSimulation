/**
 * @file packetStream.hpp
 * @author Ryan Butler
 * @brief Defines the packet stream interface between the simulator and the logger. 
 * @date 2026-11-29
 * 
 * @copyright Copyright (c) 2026
 * 
 */

#include <memory>

#include "logger.hpp"
#include "comms.hpp"

//template <typename... Packets> // types of all the possible "packets" to transfer
class PacketStream {

    std::unique_ptr<CarLogger> logger_;
    CommunicationsManager& comms;
    public: 
    PacketStream();

    std::unique_ptr<CarLogger> logger;
};