/**
 * @file DBReader.cpp
 * @author Ryan Butler
 * @brief Implements the DB Reader class
 * @version 0.1
 * @date 2025-10-18
 * 
 * @copyright Copyright (c) 2025
 * 
 */

#include "database/DBReader.hpp"
#include "database/queryGenerator.hpp"

#include <format>
#include <iostream>
#include <pqxx/pqxx>
#include <unordered_map>
#include <cstdlib> 
#include "shared/databaseTags.hpp"

DBReader::DBReader(bool testDB){
    if (testDB){
        connectionStr_ = "host=localhost port=5432 dbname=trafficDBTest";
    } else {
        connectionStr_ = "host=localhost port=5432 dbname=trafficDB";
    }
}

namespace {

std::expected<pqxx::connection, std::string> getConnection(std::string connStr){
    try {   
        return pqxx::connection(connStr);
    } catch(const std::exception& e) {
        return std::unexpected(std::format("Error Connecting to the database: {}", e.what()));
    }
}

/**
 * @brief Utility to fill in an object of type T with values from a database row
 * 
 * @tparam T Class/Struct to fill in. This type should be annotated with DBTag::Table() (but this is not enforced)
 * @param obj Object to fill in. Assumes a POD struct 
 * @param row Database row that has keys matching elements in struct T
 */
template <class T>
void fromRow(T& obj, const pqxx::row& row){
    constexpr auto ctx = std::meta::access_context::current();
    template for (constexpr auto mem : std::define_static_array(std::meta::nonstatic_data_members_of(^^T, ctx))){

        if constexpr (std::define_static_array(std::meta::annotations_of_with_type(mem, ^^DBTags::ExcludeFromTable)).empty()) {
            using mem_t = typename [:std::meta::type_of(mem):];

            // The colname that we are getting is dependient on a Column type tag
            std::string colname;
            static constexpr auto annotations = std::define_static_array(std::meta::annotations_of_with_type(mem, ^^DBTags::Column));

            if constexpr (!annotations.empty()){
                colname = std::meta::extract<DBTags::Column>(std::meta::constant_of(annotations.front())).name;    
            } else {
                colname = std::meta::identifier_of(mem);
            }
            obj.[:mem:] = row[colname].template as<mem_t>();
        }
    }
}

} // anonymous namespace


// JOB DATA

std::expected<JobData, std::string> DBReader::queryJobs(std::string jobname){
    std::string querystr = std::format("SELECT jobname, configfile, status, error, followModel, numCars, runtime FROM TrafficJobs WHERE jobname = '{}'", jobname);

    auto connect = getConnection(connectionStr_);
    if (!connect){return std::unexpected(connect.error());}
    pqxx::work tx{*connect};
    pqxx::result result;
    try {
        result = tx.exec(querystr);
    } catch(const std::exception& e) {
        return std::unexpected(std::format("Error executing SELECT query: {}",  e.what()));
    }

    if (result.empty()) {
        return std::unexpected("No job named " + jobname);
    }
    pqxx::row r = result[0];
    std::string name, cfgfile, error, status, followModel;
    int numCars;
    float runtime;
    try {
        name = r["jobname"].as<std::string>();
        cfgfile = r["configfile"].as<std::string>();
        error = r["error"].as<std::string>();
        status = r["status"].as<std::string>();
        followModel = r["followModel"].as<std::string>();
        numCars = r["numCars"].as<int>();
        runtime = r["runtime"].as<float>();

    } catch(const std::exception& e) {
        return std::unexpected("Error converting name, cfgfile, error or status to a string");
    }

    return JobData{name, cfgfile, error, status, followModel, numCars, runtime};
}

std::expected<std::vector<JobData>, std::string> DBReader::queryJobs(){
    std::string querystr = std::format("SELECT jobname, configfile, status, error, followModel, numCars, runtime FROM TrafficJobs");
    auto connect = getConnection(connectionStr_);
    if (!connect){return std::unexpected(connect.error());}
    pqxx::work tx{*connect};
    std::vector<JobData> data;
    try {
        for (auto [name, cfg, status, error, followModel, numCars, runtime] : tx.query<std::string, std::string, std::string, std::string, std::string, int, float>(querystr)){
            data.push_back({name, cfg, error, status, followModel, numCars, runtime});
        }    
    } catch(const std::exception& e) {
        return std::unexpected(std::format("Error in SELECT query from DB Reader: ", e.what()));
    }
    
    return data;
}

// CAR METADATA

std::expected<CarMetadata, std::string>  DBReader::queryCars(std::string jobname, int carid){
    auto connect = getConnection(connectionStr_);
    if (!connect){return std::unexpected(connect.error());}
    pqxx::work tx{*connect};

    std::string querystr = std::format("SELECT follow_a, follow_b, follow_c, politeness, desired_vel FROM CarData INNER JOIN TrafficJobs ON TrafficJobs.JobID = CarData.JobID WHERE jobname = '{}' and carid = {}", jobname, carid);
    pqxx::result result = tx.exec(querystr);
    if (result.empty()) {
        return std::unexpected(std::format("No car with id {} in job named {}", carid, jobname));
    }
    try {
        pqxx::row r = result[0];
        FollowModelParams modelParams = {
            r["follow_a"].as<float>(),
            r["follow_b"].as<float>(),
            r["follow_c"].as<float>()
        };
        return CarMetadata{modelParams, r["politeness"].as<float>(), r["desired_vel"].as<float>(), carid};
    } catch(const std::exception& e) {
        return std::unexpected(std::format("Error getting Car Metadata: {}", e.what()));
    }
}

std::expected<std::vector<CarMetadata>, std::string> DBReader::queryCars(std::string jobname){
    auto connect = getConnection(connectionStr_);
    if (!connect){return std::unexpected(connect.error());}
    pqxx::work tx{*connect};
    std::string querystr = std::format("SELECT carid, follow_a, follow_b, follow_c, politeness, desired_vel FROM CarData INNER JOIN TrafficJobs ON TrafficJobs.JobID = CarData.JobID WHERE jobname = '{}'", jobname);

    std::vector<CarMetadata> data;
    
    try {
        for (auto [carid, a, b, c, p, v] : tx.query<int, float, float, float, float, float>(querystr)){
            data.push_back({{a,b,c}, p, v, carid});
        }
    }
    catch(const std::exception& e){
        return std::unexpected(std::format("Error Querying all Cars from {}: {}", jobname, e.what()));
    }

    if (data.empty()){
        return std::unexpected("No Data found. Check to see if the job exists");
    }
    return data;
}

// RAW DATA 

std::expected<RawData, std::string>  DBReader::queryData(std::string jobname, int carid){
    std::string querystr = std::format("SELECT x, v, t, lane FROM snapshotData INNER JOIN TrafficJobs ON TrafficJobs.JobID = snapshotData.jobid WHERE TrafficJobs.jobname = '{}' and snapshotData.carid = {} ORDER BY snapshotData.t ASC", jobname, carid);
    auto connect = getConnection(connectionStr_);
    if (!connect){return std::unexpected(connect.error());}
    pqxx::work tx{*connect};
    
    RawData raw;
    raw.id_ = carid;
    try {
        for (auto [x, v, t, l] : tx.query<float, float, float, int>(querystr)){
            raw.x_.push_back(x);
            raw.v_.push_back(v);
            raw.t_.push_back(t);
            raw.l_.push_back(l);
        }
    } catch(const std::exception& e) {
        return std::unexpected(std::format("Error querying Raw Data from car {} in job {}: {}",jobname, carid, e.what()));
    }
        
    if (raw.t_.empty()){
        return std::unexpected(std::format("No car snapshot data from car {} found", carid));
    }
    return raw;
}

std::expected<std::vector<RawData>, std::string> DBReader::queryData(std::string jobname){

    std::string querystr = std::format("SELECT carid, x, v, t, lane FROM snapshotData INNER JOIN TrafficJobs ON TrafficJobs.JobID = snapshotData.jobid WHERE TrafficJobs.jobname = '{}' ORDER BY snapshotData.carid ASC, snapshotData.t ASC", jobname);

    auto connect = getConnection(connectionStr_);
    if (!connect){return std::unexpected(connect.error());}
    pqxx::work tx{*connect};

    // Holds a vector of snapshots for each car
    std::vector<RawData> alldata;
    alldata.push_back(RawData());
    alldata.back().id_ = 0;
    try {
        for (auto [id, x, v, t, l] : tx.query<int, float, float, float, float>(querystr)){
            if (id != alldata.back().id_){
                alldata.push_back(RawData());
                alldata.back().id_ = id;
            } // sorted by id, so new car data
            alldata.back().x_.push_back(x);
            alldata.back().v_.push_back(v);
            alldata.back().t_.push_back(t);
            alldata.back().l_.push_back(l);
        }
    }
    catch(const std::exception& e) {
        return std::unexpected(std::format("Error reading raw data from all cars for job {}: {}. Error on car {}", jobname, e.what(), alldata.back().id_));
    }
    return alldata;
}

std::expected<TimeSeries, std::string> DBReader::queryData(std::string jobname, 
    std::optional<double>x0, std::optional<double>x1,
    std::optional<double>t0, std::optional<double>t1){

    // Set boundaries
    float xmin = x0.value_or(0.0);
    float xmax = x1.value_or(std::numeric_limits<float>::max());
    float tmin = t0.value_or(0.0);
    float tmax = t1.value_or(std::numeric_limits<float>::max());

    auto connect = getConnection(connectionStr_);
    if (!connect){return std::unexpected(connect.error());}
    pqxx::work tx{*connect};
    TimeSeries data;
    std::string querystr = std::format("SELECT carid, x, v, t, lane FROM snapshotData INNER JOIN TrafficJobs ON TrafficJobs.JobID = snapshotData.jobid WHERE TrafficJobs.jobname = '{}' and snapshotData.t BETWEEN {} AND {} and snapshotData.x BETWEEN {} AND {} ORDER BY snapshotData.t ASC, snapshotData.carid ASC",
                                         jobname, tmin, tmax, xmin, xmax);
    try {
        for (auto [id, x, v, t, l] : tx.query<int, float, float, float, int>(querystr)){
            if (data.timestamps_.empty() or data.timestamps_.back() != t){
                data.timestamps_.push_back(t);
                data.snapshots_.push_back({});
            }
            data.snapshots_.back().push_back({id, x, v, l});
        }

    } catch(const std::exception& e) {
        return std::unexpected(std::format("Error reading spatial data from job {}: {}", jobname, e.what()));
    }
    return data;
}


std::expected<Environment, std::string> DBReader::queryEnvironment(std::string jobname){
    auto connect = getConnection(connectionStr_);
    if (!connect){return std::unexpected(connect.error());}
    pqxx::work tx{*connect};

    Environment env;
    pqxx::params params{jobname};
    QueryGenerator qGen;
    std::string segmentsQuery = qGen.select<Environment::LaneSegment>(" INNER JOIN TrafficJobs ON TrafficJobs.jobID = laneSegments.jobID WHERE TrafficJobs.jobname = $1 ORDER BY laneSegments.position ASC, laneSegments.segmentStart ASC");
    std::string envQuery =  qGen.select<Environment>(" INNER JOIN TrafficJobs ON TrafficJobs.JobID = environment.jobID WHERE TrafficJobs.jobname = $1");
    try {
        pqxx::result res = tx.exec(segmentsQuery, params);
        for (const pqxx::row& r : res){

            double start = r["segmentStart"].as<double>();
            double end = r["segmentEnd"].as<double>();
            int position = r["position"].as<int>();
            
            // Empty unpopulated lane
            if (r["rate"].is_null()){
                env.emptySegments_.push_back({start, end, std::nullopt, position});
            } else { // normal segment
                double rate = r["rate"].as<double>();
                env.segments_.push_back({start, end, rate, position});
            }
        }

        pqxx::row row = tx.exec(envQuery, params).one_row();
        fromRow(env, row);
        // env.nlanes = row["numLanes"].as<int>();
        // env.x0 = row["x0"].as<double>();
        // env.xf = row["xf"].as<double>();

        return env;

    } catch(const std::exception& e) {
        return std::unexpected(std::format("Error reading environment data from job {}: {}", jobname, e.what()));
    }
}

std::expected<Checkpoint, std::string> DBReader::queryCheckpoint(std::string jobname, double t){
    auto connect = getConnection(connectionStr_);
    if (!connect){return std::unexpected(connect.error());}

    Checkpoint check;
    pqxx::params params{jobname, t};
    QueryGenerator qGen;
    std::string factoryQuery =  qGen.select<CarFactoryState>(" INNER JOIN TrafficJobs ON TrafficJobs.jobID = carFactories.jobID WHERE TrafficJobs.jobname = $1 AND carFactories.time = $2");
    std::string flowQuery =  qGen.select<FlowGeneratorState>(" INNER JOIN TrafficJobs ON TrafficJobs.JobID = flowGenerators.jobID WHERE TrafficJobs.jobname = $1 AND flowGenerators.time = $2", {"lane", "x"});
    pqxx::work tx{*connect};

    try {
        // Car Factory
        pqxx::row factory = tx.exec(factoryQuery, params).one_row();
        fromRow(check.factoryState_, factory);

        // Flow Generator;
        pqxx::result flows = tx.exec(flowQuery, params);
        for (const pqxx::row& r : flows){
            FlowGeneratorState state;
            fromRow(state, r);

            size_t lane = r["lane"].as<size_t>();
            double position = r["x"].as<size_t>();
            check.flowStates_.insert({std::make_pair(lane, position), state});
        }
    } catch(const std::exception& e)  {
        return std::unexpected(std::format("Error querying for checkpoint at time t = {}: {}", t, e.what()));
    }
    check.timestamp_ = t;
    return check;
}

std::expected<std::vector<double>, std::string> DBReader::queryValidCheckpoints(std::string jobname){
    auto connect = getConnection(connectionStr_);
    if (!connect){return std::unexpected(connect.error());}

    std::string query = std::format("SELECT DISTINCT time FROM carFactories INNER JOIN TrafficJobs ON TrafficJobs.jobID = carFactories.jobID WHERE TrafficJobs.jobname = '{}' ORDER BY time", jobname);
    pqxx::work tx{*connect};
    std::vector<double> timestamps;
    try {   
        auto rows = tx.exec(query);
        for (const pqxx::row& r : rows){
            timestamps.push_back(r["time"].as<double>());
        }
    } catch(const std::exception& e) {
        return std::unexpected(std::format("Error querying for valid checkpoints: {}", e.what()));
    }
    return timestamps;
}

std::expected<std::vector<int>, std::string> DBReader::getJobId(std::string jobname) {
    
    auto connect = getConnection(connectionStr_);
    if (!connect){return std::unexpected(connect.error());}
    pqxx::work tx{*connect};
    std::vector<int> ids;
    std::string querystr = std::format("SELECT jobID FROM TrafficJobs WHERE jobname = '{}'", jobname);
    try {
        for (auto [id] : tx.query<int>(querystr)){
            ids.push_back(id);
        }
        if (ids.empty()){
            return std::unexpected(std::format("No jobs with job name \"{}\" not found", jobname));
        } else {
            return ids;
        }
    } catch(const std::exception& e) {
        return std::unexpected(std::format("Error checking getting job id from job {}: {}", jobname, e.what()));
    }
}

DBResponse DBReader::deleteJob(std::string jobname){

    auto deleteJobByID = [this, &jobname](const std::vector<int>&  jobids) -> DBResponse {
        try {
            for (const int& id : jobids){
                auto connect = getConnection(connectionStr_);
                if (!connect){return std::unexpected(connect.error());}
                pqxx::work tx{*connect};
                for (std::string table : {"snapshotData", "CarData", "laneSegments", "environment", "flowGenerators", "carFactories", "TrafficJobs"}){
                    std::string querystr = std::format("DELETE FROM {} WHERE jobid = '{}'", table, id);
                    tx.exec(querystr);
                }
                tx.commit();
            }
            return DBResponse{};
        } catch(const std::exception& e) {
            std::string errMsg = std::format("Error deleting {} from database: {}", jobname, e.what());
            return std::unexpected(errMsg);
        }
    };
    return getJobId(jobname).and_then(deleteJobByID);
}
