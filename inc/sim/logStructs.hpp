/**
 * @file logStructs.hpp
 * @author Ryan Butler
 * @brief Header for car logging structs
 * @version 0.1
 * @date 2026-04-12
 * 
 * @copyright Copyright (c) 2026
 * 
 */
#pragma once
#include <cstddef>
#include <cstdint>
#include "packetTypes.hpp"
#include "shared/databaseTags.hpp"

/**
 * @brief Struct containing the minimum data about each car at a given timestep
 * @details Enough information to reconstruct and visualize the simulation with ffmpeg. 
 */

 struct [[=PacketType::SNAPSHOT_DATA]]CarSnapshot {
    std::size_t id;  ///< Car id
    double x;        ///< Position
    double v;        ///< Velocity
    double t;        ///< Time
    uint16_t l;      ///< Lane
};

/**
 * @brief Struct containing data about a specific car
 * @details Data is specific to the car follow model and is consistent across all timesteps
 */
struct [[=PacketType::CAR_DATA, =DBTags::Table("carData")]]CarData {
    double follow_a;     ///< Acceleration
    double follow_b;     ///< Braking
    double follow_c;     ///< Max braking in Gipps, min gap in IDM
    double politeness;     ///< Lane changing politeness
    double desired_vel;  ///< Desired velocity
    size_t carID;    ///< Car id
};

/// @brief Simple struct to hold simulator stats
struct SimulationStats {
    double runtime_; ///< Simulation runtime in seconds
};
