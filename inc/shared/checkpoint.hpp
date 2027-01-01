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
#include "databaseTags.hpp"

/**
 * @brief Struct encapsulating the state oxf the FlowGenerator. 
 * 
 */
struct [[=DBTags::Table("flowGenerators")]] FlowGeneratorState {
    uint64_t rng; ///< Number of rng rolls
    std::string genDist; ///< Serialized state of the uniform generation rng (0-1)
    std::string v0Dist; ///< Serialized state of the initial velocity normal distribution
    std::string vDesDist; ///< Serialized state of the desired velocity normal distribution
    int genAttempts; ///< Used to tick the time forward
    long flowsLeft; ///< Number of flows left in the hour
    long timestepsLeft; ///< Number of timestamps left in the hour

    friend bool operator==(const FlowGeneratorState& f1, const FlowGeneratorState& f2) {
        return equality::operatorEquals(f1, f2);
    }
};

/**
 * @brief Struct representing the entire state of the CarFactory. 
 * 
 */
struct [[=DBTags::Table("carFactories")]] CarFactoryState {
    std::string aDist; ///< Serialized state of the normal distribution for a term of the follow model
    std::string bDist; ///< Serialized state of the normal distribution for b term of the follow model
    std::string cDist; ///< Serialized state of the normal distribution for c term of the follow model
    std::string pDist; ///< Serialized state of the normal distribution for politeness term of the lane change model
    size_t nextCarId; ///< Car id of the next car generated without supplying all parameters
    uint64_t rng; ///< Number of rng engine rolls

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
