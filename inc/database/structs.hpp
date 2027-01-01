// Defines the structs populated by the DB Reader and translated by the 
// api controller. 
#pragma once
#include <vector>
#include <string>
#include "shared/databaseTags.hpp"

/**
 * @brief Struct to hold top level job data. Unique to each job. 
 * 
 */
struct JobData {
    [[=DBTags::Column("jobname")]]     std::string jobName_;
    [[=DBTags::Column("configfile")]]  std::string cfgPath_; // Text of the entire yaml file. 
    [[=DBTags::Column("error")]]       std::string errorMsg_; // Is empty when no error is present
    [[=DBTags::Column("status")]]      std::string status_;
    [[=DBTags::Column("followModel")]] std::string driverModel_;
    [[=DBTags::Column("numCars")]]     int numCars_;
    [[=DBTags::Column("runtime")]]     float runtime_;
};

/**
 * @brief Follow model parameters.
 * 
 */
struct FollowModelParams {
    [[=DBTags::Column("follow_a")]] float a_; ///< acceleration
    [[=DBTags::Column("follow_b")]] float b_; ///< braking corefficient
    [[=DBTags::Column("follow_c")]] float c_; ///< Either max braking or safety gap depending on follow model
};

/**
 * @brief Struct to hold Car Metadat coming from the database 
 * 
 */
struct CarMetadata {
    [[=DBTags::skipMem]]               FollowModelParams model_; ///< Follow Model
    [[=DBTags::skipMem]]               int id_; ///< Car ID
    [[=DBTags::Column("politeness")]]  float politeness_;
    [[=DBTags::Column("desired_vel")]] float vDes_; ///< desired velocity
};

/**
 * @brief Struct to hold all the raw snapshot data for a given car. 
 * 
 */
struct RawData {
    std::vector<float> x_;
    std::vector<float> v_;
    std::vector<float> t_;
    std::vector<float> l_;
    int id_;
};

/**
 * @brief Struct holding an individual snapshot data (X, V, T, l) for the API. 
 * 
 */
struct Snapshot {
    int id_;
    float x_;
    float v_;
    int l_;
};

/**
 * @brief Struct to hold Database's data as a time series
 * 
 */
struct TimeSeries {
    std::vector<float> timestamps_; ///< All timestamps found (sorted)
    std::vector<std::vector<Snapshot>> snapshots_; ///< All car snapshots found by timestamp. 
};

/**
 * @brief Status of the job. 
 * 
 */
enum class JobStatus : uint8_t {
    INVALID = 0, // Jobs that can't parse
    QUEUED = 1,
    RUNNING = 2,
    DONE = 3,
    ERROR = 4 // Jobs that throw runtime errors
};
