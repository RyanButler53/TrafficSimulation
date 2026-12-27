/**
 * @file initialState.hpp
 * @author Ryan Butler
 * @brief Namespace/class to build cars from a time series input. Needs a path of previous run data. 
 * @version 0.1
 * @date 2026-09-19
 * 
 * @copyright Copyright (c) 2026
 * 
 */

#pragma once

#include <filesystem>
#include <yaml-cpp/yaml.h>
#include "highway.hpp"
#include "carFactory.hpp"

/**
 * @brief Abstract class that encapsulates all the data needed to construct the initial state of the
 * highway. Derived classes implement a way to reconstruct the state from checkpoints from various forms
 * of logging or from a discrete initial state
 * 
 */
class InitialStateGenerator {

    public:

    /**
     * @brief Struct to hold car metadata parsed from the Car Metadata csv
     * 
     */
    struct Metadata {
        double a;
        double b; 
        double c;
        double p;
        double vdes;
    };

    /**
     * @brief Struct to hold snapshot data parsed from the specific 
     * 
     */
    struct SnapshotData {
        double x;
        double v;
        int lane;
    };


    virtual ~InitialStateGenerator() {}

    /**
     * @brief Populates the provided highway with the state of the system at time t
     * 
     * @param highway empty highway object to populate
     * @param t Time t. Derived classes determine how to interpret their data source to build the cars
     * at this timestep. 
     * @param factory Car factory to build the cars. Ensures that the correct driver model is used
     * @return std::expected<void, std::string> Nothing on success, error string on error. Error string would be
     * if a car is out of bounds or if two cars overlap. 
     */
    virtual std::expected<void, std::string> populateHighway(std::shared_ptr<Highway> highway, double t, std::shared_ptr<CarFactory> factory) = 0;
protected:

    /**
     * @brief Initializes the state of the highway from the metadata and snapshots
     * 
     * @param metadata Mapping between car id and metadata structs for all cars on the highway
     * @param snapshots Car snapshots with initial positions of each car
     * @param factory Car factory used to make the cars with given metadata and positions. 
     * @param hwy Highway with empty lanes to fill. 
     * @param t Timestamp of the checkpoint and initial timestamp of each car and flow generator. 
     */
    void initializeState(const std::unordered_map<size_t, InitialStateGenerator::Metadata>& metadata, 
        const std::unordered_map<size_t, InitialStateGenerator::SnapshotData>& snapshots,
        std::shared_ptr<CarFactory> factory,
        std::shared_ptr<Highway> hwy, 
        double t);

};

/**
 * @brief Abstract class representing the File State. Provides utility functions for the IndividualFile
 * and Time Series File generators including CSV parsing utilities
 * 
 */
namespace FileState {


    /**
     * @brief Parses the car metadata in car_metadata.csv file. 
     * 
     * @param csv CSV file to parse
     * @param ids IDs of cars to look for
     * @return std::expected<std::unordered_map<size_t, InitialStateGenerator::Metadata>, std::string> Mapping of ids -> car metadata
     */
    std::expected<std::unordered_map<size_t, InitialStateGenerator::Metadata>, std::string> getCarMetadata(std::filesystem::path csv, std::unordered_set<size_t>&& ids);

    /**
     * @brief Utility to parse checkpoint.yml files and get state of the car factory
     * 
     * @param path Path to yaml file
     * @return CarFactoryState object represeting the state of the car factory
     */
    CarFactoryState getCarFactoryState(std::string path);

    /**
     * @brief Gets the state of all the flow generators from the checkpoint.yml file
     * 
     * @param path Path to yaml file
     * @return std::map<std::pair<size_t, double>, FlowGeneratorState> Mapping of {lane, x} -> flow generator state with rng states
     */
    std::map<std::pair<size_t, double>, FlowGeneratorState> getFlowGeneratorStates(std::string path);

    /**
     * @brief Sets the flow generator state for all flow generators in the highway. 
     * 
     * @param highway Highway to modify
     * @param filepath Yaml checkpoint file containing the flow generators and car factory states. 
     */
    void setFlowGeneratorState(std::shared_ptr<Highway> highway, std::string filepath);

  
    /**
     * @brief Gets all the valid checkpoints for the previous job. 
     * 
     * @param folder Checkpoints folder to search for checkpoint.yaml files in
     * @return std::expected<std::vector<double>, std::string> Vector of timestamps on success, string error if unable to parse the filename
     */
    std::expected<std::vector<double>, std::string> getValidCheckpoints(std::string folder);
};

/**
 * @brief Class representing the initial state from an individual car logging (logtype = file)
 * 
 */
class IndividualFileState : public InitialStateGenerator {
    std::filesystem::path folder_;


    /// @brief Map holding car ids and data of cars found to be within the lane boundaries at the checkpoint timestamp
    std::unordered_map<size_t, InitialStateGenerator::SnapshotData> m_cars;

    public:
    IndividualFileState(std::filesystem::path directory);

    std::expected<void, std::string> populateHighway(std::shared_ptr<Highway> highway, double t, std::shared_ptr<CarFactory> factory) override;
};

/**
 * @brief Initial state generator for time series file logging (logtype = time-series)
 * 
 */
class TimeSeriesFileState : public InitialStateGenerator {
    std::filesystem::path folder_;

    public:
    TimeSeriesFileState(std::filesystem::path directory);

    std::expected<void, std::string> populateHighway(std::shared_ptr<Highway> highway, double t, std::shared_ptr<CarFactory> factory) override;
};

/**
 * @brief Initial state generator for any flavor of database logging (logtype = db or test)
 * 
 */
class DatabaseState : public InitialStateGenerator {
    std::string jobname_;
    bool useTestDB_;

    public:
    DatabaseState(std::string jobname, bool useTestDB);

    std::expected<void, std::string> populateHighway(std::shared_ptr<Highway> highway, double t, std::shared_ptr<CarFactory> factory) override;
};

// /**
//  * @brief Initial State generator for a discrete initial state spelled out in the input file. 
//  * @note only available for non-checkpointed simulations since the checkpoint sets initial state. 
//  * 
//  */
// class DiscreteState : public InitialStateGenerator {
//     YAML::Node discreteNode_; 

//     public:
//     DiscreteState(YAML::Node cfgnode);

//     std::expected<void, std::string> populateHighway(std::shared_ptr<Highway> highway, double t, std::shared_ptr<CarFactory> factory) override;
// };
