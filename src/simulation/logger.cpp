/**
 * @file logger.cpp
 * @author Ryan Butler (rmbutler@outlook.com)
 * @brief  Implements the Car Logger Base class, File Logger and Database Logger
 * @note Relies on libpqxx and libpostgres
 * @version 0.2
 * @date 2025-07-13
 * 
 * @copyright Copyright (c) 2025
 * 
 */

#include "sim/logger.hpp"
#include <numeric>
#include <fstream>
#include <chrono>
#include <format>
#include <iostream>
#include <ranges>
#include <yaml-cpp/yaml.h>

// Database
#include <pqxx/pqxx>
#include "database/databaseInit.hpp"

namespace fs = std::filesystem;

namespace {
    consteval bool has_packet_type(std::meta::info r) {
        return !std::meta::annotations_of_with_type(r, ^^PacketType).empty();
    }
    
    consteval PacketType packet_type_of(std::meta::info r) {
        return std::meta::extract<PacketType>( std::meta::annotations_of_with_type(r, ^^PacketType).front());
    }
}

std::expected<void, std::string> CarLogger::logPacket(DataPacket::ptr packet){

    PacketType pkt = packet->packetType();
    std::expected<void, std::string> result;
    template for (constexpr auto func : std::define_static_array(std::meta::members_of(^^CarLogger, std::meta::access_context::current()))) {
        if constexpr (std::meta::is_pure_virtual(func) && has_packet_type(func)) {
            if (pkt == packet_type_of(func)) {
                return this->[:func:](packet);
            }
        }
    }
    return {};
}

// FILE LOGGER

FileLogger::FileLogger(std::string basepath, std::filesystem::path config):basepath_{basepath}{
    // create the directory if it doesn't exist and clear it out if it does
    if (fs::exists(basepath_)){
        fs::remove_all(basepath);
    }
    fs::create_directories(basepath_);
    fs::copy_file(config, basepath_ / config.filename());
}

std::filesystem::path FileLogger::basePath(){
    return basepath_;
}

std::expected<void, std::string> FileLogger::logFailure(std::string message) {
    std::ofstream errorOut(basepath_ / fs::path("error.txt"));
    errorOut << "Job failed:\n " << message << std::endl;
    errorOut.close();
    return {};
}

std::expected<void, std::string> FileLogger::writeStats(SimulationStats s) {
    std::ofstream statsOut(basepath_ / fs::path("stats.txt"));
    statsOut << "Runtime: " << s.runtime_ << " seconds" << std::endl;
    statsOut.close();
    return {};
}

std::expected<void, std::string> FileLogger::writeCars(DataPacket::ptr& carPacket){

    std::vector<CarData> data = dynamic_cast<CarMetadataPacket*>(carPacket.get())->moveData();

    fs::path fname = basepath_ / fs::path("car_stats.csv");
    std::ranges::sort(data, [](const CarData& c1, const CarData& c2){return c1.id < c2.id;});
    if(!fs::exists(fname)){
        std::ofstream out(fname);
        out << "id,a,b,c,p,vdes\n";
    }

    std::ofstream logfile(fname, std::ios::app);
    for (const CarData& c : data){
        logfile << c.id << "," << c.a << ","<< c.b << "," << c.c<< "," << c.p << "," << c.vdes <<"\n";
    }
    return {};
}

namespace {
    std::expected<void, std::string> writeToYamlFile(YAML::Node node, std::string filetype, std::filesystem::path fname){
        YAML::Emitter envyaml;
        std::ofstream fileout(fname);
        if (!fileout.is_open()){
            return std::unexpected(std::format("Unable to open {} file!", filetype));
        }
        envyaml << node;
        fileout << envyaml.c_str();
        fileout.close();
        return {};
    }

} // anonymous namespace 

std::expected<void, std::string> FileLogger::logEnvironment(const Environment& env){
    YAML::Node node;
    node["nlanes"] = env.nlanes;
    node["x0"] = env.x0;
    node["xf"] = env.xf;

    // Road Segments
    YAML::Node segments, emptySegments;
    
    for (const Environment::LaneSegment& seg : env.segments_){
        YAML::Node segment;
        segment["start"] = seg.start;
        segment["end"] = seg.end;
        if (!seg.rate) {return std::unexpected("Road segment had undefined flow rate");}
        segment["rate"] = seg.rate.value();
        segment["position"] = seg.position;
        segments.push_back(segment);
    }

    for (const Environment::LaneSegment& eseg : env.emptySegments_){
        YAML::Node segment;
        segment["start"] = eseg.start;
        segment["end"] = eseg.end;
        segment["position"] = eseg.position;
        emptySegments.push_back(segment);
    }

    node["road-segments"] = segments;
    node["empty-segments"] = emptySegments;

    std::filesystem::path fname = basepath_ / "environment.yml";
    return writeToYamlFile(node, "environment", fname);
}

std::expected<void, std::string> FileLogger::logCheckpoints(DataPacket::ptr& checkpointPacket){
    std::vector<Checkpoint> cpoints = dynamic_cast<CheckpointPacket*>(checkpointPacket.get())->moveData();

    std::expected<void, std::string> result;
    std::error_code ec;
    std::filesystem::create_directory(basepath_ / "checkpoints", ec);
    if (ec){
        return std::unexpected(std::format("Error creating directories: {}", ec.message()));
    }
    for (auto checkpoint : cpoints){
        YAML::Node node;
        node["timestamp"] = checkpoint.timestamp_;
        YAML::Node carFactory, flowGenerators;
    
        // Car Factory
        static constexpr auto ctx = std::meta::access_context::current();
        template for (constexpr std::meta::info mem : std::define_static_array(std::meta::nonstatic_data_members_of(^^CarFactoryState, ctx))){
            carFactory[std::meta::identifier_of(mem)] = checkpoint.factoryState_.[:mem:];
        }
        node["car-factory"] = carFactory;
    
        // Flow Generators
        for (auto& [id, flowGen] : checkpoint.flowStates_){
            YAML::Node flowNode;
            auto [lane, x] = id;
            flowNode["lane"] = lane;
            flowNode["position"] = x;
            template for (constexpr std::meta::info mem : std::define_static_array(std::meta::nonstatic_data_members_of(^^FlowGeneratorState, ctx))){
                flowNode[std::meta::identifier_of(mem)] = flowGen.[:mem:];
            }
            flowGenerators.push_back(flowNode);
        }
        node["flow-generators"] = flowGenerators;
        
        std::string fname = std::format("checkpoint_t={:.3f}.yml", checkpoint.timestamp_);
        std::filesystem::path fpath = basepath_ / "checkpoints" / fname;
        result = writeToYamlFile(node, std::format("Checkpoint t = {}", checkpoint.timestamp_), fpath);
        if (!result){
            return result;
        }
    }
    return {};
}

// INDIVIDUAL CAR BASED FILE LOGGER
std::expected<void, std::string> IndividualCarLogger::writeSnapshots(DataPacket::ptr& snapshotPacket){

    std::vector<CarSnapshot> snapshots = dynamic_cast<CarSnapshotPacket*>(snapshotPacket.get())->moveData();

    std::unordered_map<size_t, std::vector<CarSnapshot>> byCar;
    partition(std::move(snapshots), byCar);
    for (const auto& [i, cars] : byCar){
        // If file doesn't exist, make it
        fs::path fname = basePath() / fs::path("car" + std::to_string(i) + ".csv");
        if (!fs::exists(fname)){
            std::ofstream out(fname);
            out << "x,v,t,l\n";
        }
        
        std::ofstream logfile(fname, std::ios::app);
        for (const CarSnapshot& c : cars){
            logfile << c.x << "," << c.v << ","<< c.t << "," << c.l<<"\n";
        }
        logfile.close();
    }
    return {};
}

void IndividualCarLogger::partition(std::vector<CarSnapshot>&& snapshots, std::unordered_map<size_t, std::vector<CarSnapshot>>& partitions){
    for (CarSnapshot& snapshot : snapshots){
        size_t id = snapshot.id;
        if (!partitions.contains(id)){
            partitions[id] = {};
        }
        partitions[id].push_back(std::move(snapshot));
    }
    for (auto& [_, logs] : partitions){
        std::ranges::sort(logs, [](const CarSnapshot& c1, const CarSnapshot& c2){return c1.t < c2.t;});
    }
}

// FILE TIME SERIES LOGGER
std::expected<void, std::string> TimeSeriesLogger::writeSnapshots(DataPacket::ptr& snapshotPacket) {

    std::vector<CarSnapshot> snapshots = dynamic_cast<CarSnapshotPacket*>(snapshotPacket.get())->moveData();

    // All snapshots coming from the comms library as a block with many timestamps together
    // Split into segments and write to disk
    std::vector<CarSnapshot>::iterator cur= snapshots.begin();
    while (cur != snapshots.end())
    {
        double t = cur->t;
        auto equalTimes = [t](const CarSnapshot& s){
            return s.t == t;
        };
        auto compareIds = [](const CarSnapshot& s1, const CarSnapshot& s2){
            return s1.id < s2.id;
        };
        std::vector<CarSnapshot>::iterator endOfSegment = std::find_if_not(cur, snapshots.end(), equalTimes);
        std::sort(cur, endOfSegment, compareIds);

        // Write snapshots to disk in "segments"
        fs::path fname = basePath() / fs::path("time_" + std::format("{:.3f}",t)+ ".csv");
        std::ofstream logfile(fname);
        logfile << "id,x,v,l\n";
        for (;cur != endOfSegment; ++cur){
            logfile << cur->id << "," << cur->x << ","<< cur->v << "," << cur->l<<"\n";
            if (cur->t != t){
                return std::unexpected(std::format("Logging time t = {}, got t = {}", t, cur->t));
            }
        }
    }
    return {};
}


// DATABASE LOGGER

DBLogger::DBLogger(std::string jobname, std::string config, bool test):
    jobname_{jobname}, configFile_{std::filesystem::absolute(config)}{
    if (test){
        connectionStr_ = "host=localhost port=5432 dbname=trafficDBTest";
    } else {
        connectionStr_ = "host=localhost port=5432 dbname=trafficDB";
    }
}

std::expected<std::unique_ptr<DBLogger>, std::string> DBLogger::make(std::string jobname, std::string config, std::string followType, bool test){
    DBLogger* logger = new DBLogger(jobname, config, test);
    auto init = Database::initDB(test);
    if (!init){return std::unexpected("Error initializing database: " + init.error());}
    try {

        pqxx::connection connect(logger->connectionStr_);
        pqxx::work tx(connect);

        // Check if the Job exists: 
        std::string querystr = std::format("SELECT jobID FROM TrafficJobs WHERE jobname = '{}'", jobname);
        pqxx::result res = tx.exec(querystr);
        if (!res.empty()){
            return std::unexpected(std::format("Job with provided jobname {} already exists! Submit job with a different job name", jobname));
        }
        // Read in entire config file (<1KB) into memory and store in database
        std::ifstream cfgin(config);
        size_t n = std::filesystem::file_size(config);
        std::string inputfile;
        inputfile.resize(n);
        cfgin.read(inputfile.data(), n);

        std::string row = std::format("INSERT INTO trafficJobs (configfile, jobname, status, error, followModel, numCars, runtime)\nVALUES ('{}', '{}', 'QUEUED', '', '{}', 0, -1.0) RETURNING jobID", inputfile, jobname, followType);
        pqxx::result result = tx.exec(row);
        logger->jobid_ = result.one_field().as<int>();
        tx.commit();
    } catch(const std::exception& e) {
        std::unexpected(std::format("Error setting up database: {}",e.what()));
    }
    return std::unique_ptr<DBLogger>(logger);
}

 std::expected<void, std::string> DBLogger::writeSnapshots(DataPacket::ptr& snapshotPacket) {

    std::vector<CarSnapshot> snapshots = dynamic_cast<CarSnapshotPacket*>(snapshotPacket.get())->moveData();

    if (snapshots.empty()){
        return std::unexpected("No cars!");
    }

    try {
        pqxx::connection connect(connectionStr_);
        pqxx::work car_transaction(connect);
        pqxx::stream_to stream = pqxx::stream_to::raw_table(car_transaction, "snapshotData", "jobid, carid, x, v, t, lane");
        for (const auto& entry : snapshots){
            stream << std::make_tuple(jobid_, entry.id, entry.x, entry.v, entry.t, entry.l);
        }
        stream.complete();
        car_transaction.commit();
    } catch(const std::exception& e) {
        return std::unexpected(std::format("Error inserting car raw snapshot data into database: {}", e.what()));
    }
    return {};
}

std::expected<void, std::string> DBLogger::writeCars(DataPacket::ptr& carPacket) {

    std::vector<CarData> cars = dynamic_cast<CarMetadataPacket*>(carPacket.get())->moveData();

    pqxx::connection connect(connectionStr_);
    try {
        pqxx::work tx(connect);
        for (CarData& cdata : cars){
            tx.exec(std::format("INSERT INTO carData (carid, jobid, follow_a, follow_b, follow_c, politeness, desired_vel)\nVALUES ({}, {}, {}, {}, {}, {}, {})", cdata.id, jobid_, cdata.a, cdata.b, cdata.c, cdata.p, cdata.vdes));
        }
        tx.commit();
    } catch(const std::exception& e) {
        return std::unexpected(std::format("Error inserting car info data into database: {}", e.what()));
    }

    // Update the number of cars
    nCars_ += cars.size();
    return updateField("numCars", nCars_, "Number of Cars");
}

template <typename T>
std::expected<void, std::string> DBLogger::updateField(std::string key, T value, std::string errMsg){
    try {
        pqxx::connection connect(connectionStr_);
        pqxx::work finish_tx(connect);

        std::string updateStatus = std::format("UPDATE ONLY trafficJobs SET {} = '{}' WHERE jobid = '{}'", key, value, jobid_);
        finish_tx.exec(updateStatus); 
        finish_tx.commit();
        return {};
    } catch (const std::exception& e) {
        return std::unexpected(std::format("Error updating the {}: {} ", errMsg, e.what()));
    }
}

std::expected<void, std::string> DBLogger::updateStatus(std::string newStatus) {
    return updateField<std::string>("status", newStatus, "Job Status");
}

std::expected<void, std::string> DBLogger::writeStats(SimulationStats s) {
    return updateField("runtime", s.runtime_, "simulator stats");
}

std::expected<void, std::string> DBLogger::logFailure(std::string message) {
    return updateStatus("ERROR").and_then([this, &message](){return updateField("error", message, "error message");});
}

std::expected<void, std::string> DBLogger::logEnvironment(const Environment& env){
    try {
        pqxx::connection connect(connectionStr_);
        pqxx::work tx(connect);
        for (const Environment::LaneSegment seg : env.segments_){
            // std::string query = std::format("INSERT INTO laneSegments (jobid, segmentStart, segmentEnd, rate, position)\nVALUES ({}, {}, {}, {}, {})", jobid_, seg.start, seg.end, seg.rate, seg.position);
            tx.exec(
                "INSERT INTO laneSegments (jobid, segmentStart, segmentEnd, rate, position)\nVALUES ($1, $2, $3, $4, $5)",
                pqxx::params{jobid_, seg.start, seg.end, seg.rate, seg.position});
        }
        for (const Environment::LaneSegment seg : env.emptySegments_){
            // std::string query = std::format("INSERT INTO laneSegments (jobid, segmentStart, segmentEnd, rate, position)\nVALUES ({}, {}, {}, NULL, {})", jobid_, seg.start, seg.end, seg.position);
            tx.exec(
                "INSERT INTO laneSegments (jobid, segmentStart, segmentEnd, rate, position)\nVALUES ($1, $2, $3, $4, $5)",
                pqxx::params{jobid_, seg.start, seg.end, seg.rate, seg.position});
        }

        std::string query = std::format("INSERT INTO environment (jobid, x0, xf, numLanes)\nVALUES ({}, {}, {}, {})", jobid_, env.x0, env.xf, env.nlanes);
        tx.exec(query);
        
        tx.commit();
    }
    catch(const std::exception& e)
    {
        return std::unexpected(std::format("Error adding lane segments to the database: {}", e.what()));
    }
    
    return {};
}

std::expected<void, std::string> DBLogger::logCheckpoints(DataPacket::ptr& checkpointPacket){

    std::vector<Checkpoint> cpoints = dynamic_cast<CheckpointPacket*>(checkpointPacket.get())->moveData();
    for (auto checkpoint : cpoints){
        try  {
            pqxx::connection connect(connectionStr_);
            pqxx::work tx(connect);
            const CarFactoryState& factory = checkpoint.factoryState_;

            tx.exec(
                "INSERT INTO CarFactories (jobID, time, rng, aDist, bDist, cDist, pDist, nextCarId)\nVALUES ($1, $2, $3, $4, $5, $6, $7, $8)", 
                pqxx::params{jobid_, checkpoint.timestamp_, factory.rng_, factory.a_dist_, 
                             factory.b_dist_, factory.c_dist_, factory.p_dist_, factory.nextCarId_});

            // Is it ever possible to reflect on a struct, set its members to a database with a primary key annotation? 
            for (const auto& [id, fState] : checkpoint.flowStates_){
                tx.exec(
                    "INSERT INTO flowGenerators (jobId, time, lane, x, genDist, v0Dist, vDesDist, genAttempts, rng, flowsLeft, timestepsLeft) VALUES ($1, $2, $3, $4, $5, $6, $7, $8, $9, $10, $11)",
                    pqxx::params{jobid_, checkpoint.timestamp_, id.first, id.second,
                                 fState.distState_, fState.v0State_, fState.vDesState_,
                                 fState.numGens_, fState.rngState_, fState.flows_,
                                 fState.timestamps_});
            }
            tx.commit();
        } catch(const std::exception& e) {
            return std::unexpected(std::format("Error adding Car Factory and Flow Generation states to the database: {}", e.what()));
        }
    }
    return {};
}

std::expected<void, std::string> NullLogger::logFailure(std::string message){
    return message.empty() ? std::expected<void, std::string>{} : std::unexpected(message);
}

// Template Instantiations
template std::expected<void, std::string> DBLogger::updateField(std::string, size_t, std::string);
template std::expected<void, std::string> DBLogger::updateField(std::string, std::string, std::string);
template std::expected<void, std::string> DBLogger::updateField(std::string, double, std::string);
