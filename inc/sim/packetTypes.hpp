/**
 * @file packetTypes.hpp
 * @author Ryan Butler
 * @brief Enum used for describing a packet type
 * @date 2026-11-29
 * 
 * @copyright Copyright (c) 2026
 * 
 */

#pragma once

enum class PacketType : unsigned char {
    NO_DATA = 0,
    END_OF_DATA = 1,
    SNAPSHOT_DATA = 2,
    CAR_DATA = 3,
    CHECKPOINT_DATA = 4
};
