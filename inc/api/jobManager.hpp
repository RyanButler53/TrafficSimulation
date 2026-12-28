/**
 * @file jobManager.hpp
 * @author Ryan Butler
 * @brief Implements the Job Manager
 * @version 0.2
 * @date 2025-10-18
 * 
 * @copyright Copyright (c) 2025
 * 
 */

 #pragma once

#include <string>
#include <queue>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <expected>
#include "database/structs.hpp"
#include "sim/simulator.hpp"
#include "dataStructures/threadsafeQueue.hpp"


/**
 * @brief Class to encapsulate a job
 * 
 */
class Job {

    private:
    SimulatorInputs inputs_;
    uint32_t id_;
    
    public:

    /**
     * @brief Construct a new Job object
     * 
     * @param inputs Simulator inputs for the corresponding job
     * @param id Job id. Assigned by the Job Manager
     */
    Job(SimulatorInputs inputs, uint32_t id):inputs_{std::move(inputs)}, id_{id}{}

    /**
     * @brief Call operator. Runs the job
     * 
     * @return JobStatus Enumerated job status for the end of the job
     */
    JobStatus operator()();

    /**
     * @brief Reurns the job's corresponding job id. 
     * 
     * @return uint32_t Integer job id. 
     */
    uint32_t id() const {return id_;}
};



/**
 * @brief Job Manager accepts from submit endpoint. 
 * @note Job manager is independent from the API and can be 
 * constructed on its own
 * 
 */
class JobManager
{
private:

    std::vector<JobStatus> statuses_;
    ThreadsafeQueue<Job> workQueue_;
    uint32_t jobid_; // Job ID from the Job manager. NOT releated to the Database Job ID. 
    std::atomic_bool isDone_;
    std::thread workerThread_;


    /**
     * @brief Worker thread routine.
     * @details Launches a background thread that continuously runs jobs from the queue. 
     * 
     */
    void threadRoutine();

public:
    JobManager(bool delayStart = false);
    ~JobManager();

    /**
     * @brief Starts submitting jobs to the queue. 
     * @details Used for querying jobs that are still queued
     */
    void start();

    /**
     * @brief Submits a job to the queue. 
     * 
     * @param path Config file to use. 
     * @return Job ID and job name to query status
     */
    std::expected<std::pair<uint32_t, std::string>, std::string> submit(std::string path);

    /**
     * @brief Check the status of a given job id. 
     * 
     * @param id 
     * @return JobStatus 
     */
    JobStatus status(uint32_t id);
};

