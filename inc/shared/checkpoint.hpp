/**
 * @file checkpoint.hpp
 * @author Ryan Butler
 * @brief Defines the data for a simulation checkpoint
 * @version 0.1
 * @date 2026-11-22
 * 
 * @copyright Copyright (c) 2026
 * 
 */

#pragma once

#include "shared/reflectionUtil.hpp"
#include <string>
#include <vector>
#include <map>
#include "sim/packetTypes.hpp"

/**
 * @brief Struct encapsulating the state oxf the FlowGenerator. 
 * 
 */
struct FlowGeneratorState {
    uint64_t rngState_; ///< Number of rng rolls
    std::string distState_; ///< Serialized state of the uniform generation rng (0-1)
    std::string v0State_; ///< Serialized state of the initial velocity normal distribution
    std::string vDesState_; ///< Serialized state of the desired velocity normal distribution
    int numGens_; ///< Used to tick the time forward
    long flows_; ///< Number of flows left in the hour
    long timestamps_; ///< Number of timestamps left in the hour

    friend bool operator==(const FlowGeneratorState& f1, const FlowGeneratorState& f2) {
        return equality::operatorEquals(f1, f2);
    }
};

/**
 * @brief Struct representing the entire state of the CarFactory. 
 * 
 */
struct CarFactoryState {
    std::string a_dist_; ///< Serialized state of the normal distribution for a term of the follow model
    std::string b_dist_; ///< Serialized state of the normal distribution for b term of the follow model
    std::string c_dist_; ///< Serialized state of the normal distribution for c term of the follow model
    std::string p_dist_; ///< Serialized state of the normal distribution for politeness term of the lane change model
    size_t nextCarId_; ///< Car id of the next car generated without supplying all parameters
    uint64_t rng_; ///< Number of rng engine rolls

    friend bool operator==(const CarFactoryState& f1, const CarFactoryState& f2) {
        return equality::operatorEquals(f1, f2);
    }
};

/**
 * @brief Represents a snapshot of time of the entire state of the components of the system (not cars)
 * @details Contains data required to restore the state of rng in Car Factory and RNG 
 */
struct [[=PacketType::CHECKPOINT_DATA]] Checkpoint {
    double timestamp_; ///< Timestamp the checkpoint represents.

    CarFactoryState factoryState_;  ///< State of the Car Factory used for all flow generators
    std::map<std::pair<size_t, double>, FlowGeneratorState> flowStates_; /// State of the flow Generators. Mapping of {lane, x} -> Flow Generator state

};
