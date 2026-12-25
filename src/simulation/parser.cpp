#include "sim/parser.hpp"
#include "sim/simInputs.hpp"
#include "sim/highway.hpp"
#include "sim/laneInfo.hpp"
#include "sim/initialState.hpp"
#include <iostream>
#include <string>
#include <cmath>
#include <list>
#include <memory>
#include <ranges>
#include <random>
#include <filesystem>
#include <functional>
#include <expected>
#include <algorithm>
#include "database/DBReader.hpp"


std::expected<void, std::string> Parser::parseGeneral(YAML::Node node) {

    if (!node){
        return std::unexpected("Missing \"jobinfo\" field in config file");
    }

    // Gauranteed to be filled in
    totaltime_ = ParseField<double>(node, "time").value_or(100.0);
    dt_ = ParseField<double>(node, "timestep").value_or(1.0);
    seed_ = ParseField<uint64_t>(node, "seed").value_or(0);
    thinning_ = std::max(ParseField<int>(node, "thinning").value_or(1), 1);
    highwayType_ = ParseField<std::string>(node, "highway-type").value_or("cpu");

    // Checkpoints
    checkpoints_ = ParseField<std::vector<double>>(node, "checkpoints").value_or({});
    return parseJobName(node).and_then([this, node](){return parseLogger(node);});
}

std::expected<void, std::string> Parser::parseJobName(YAML::Node node){
    auto jobname = ParseField<std::string>(node, "jobname");
    if (!jobname){
        return std::unexpected(jobname.error());
    } else {
        jobname_ = *jobname;
        return {};
    }
}

std::expected<void, std::string> Parser::parseLogger(YAML::Node node){

    std::string logtype = ParseField<std::string>(node, "logtype").value_or("file");
    std::string logdir = ParseField<std::string>(node, "logdir").value_or(std::format("./{}", jobname_)); // assumes user has rw access to current dir. 
    std::string drivertype = ParseField<std::string>(node, "driverType").value_or("Gipps");

    if (logtype == "db" or logtype == "test"){
        return DBLogger::make(jobname_, configPath_, drivertype, logtype == "test").transform([this](std::unique_ptr<DBLogger> log){logger_ = std::move(log);});
    } else if (logtype == "time-series"){
        logger_ = std::make_unique<TimeSeriesLogger>(logdir, configPath_);
    } else if (logtype == "file") {
        logger_ = std::make_unique<IndividualCarLogger>(logdir, configPath_);
    } else {
        logger_ = std::make_unique<NullLogger>();
    }
    return {};
}

std::expected<void, std::string> Parser::parseCarFactory(YAML::Node cfg){

    std::string drivertype = ParseField<std::string>(cfg, "driverType").value_or("Gipps");

    if (drivertype == "Gipps"){
        double a = ParseField<double>(cfg, "driverParams", "a").value_or(2.0);
        double b = ParseField<double>(cfg, "driverParams", "b").value_or(-3.0);
        double bmax = ParseField<double>(cfg, "driverParams",  "bmax").value_or(-3.5);
        double p = ParseField<double>(cfg, "driverParams", "p").value_or(0.2);
        double a_stdev = ParseField<double>(cfg, "driverParams", "a_stdev").value_or(0);
        double b_stdev = ParseField<double>(cfg, "driverParams", "b_stdev").value_or(0);
        double bmax_stdev = ParseField<double>(cfg, "driverParams", "bmax_stdev").value_or(0);
        double p_stdev = ParseField<double>(cfg, "driverParams", "p_stdev").value_or(0);
        factory_ = std::make_shared<CarFactoryImpl<decltype(&makeGippsUpdateFunc)>>(a, b, bmax, p, a_stdev, b_stdev, bmax_stdev, p_stdev, seed_, makeGippsUpdateFunc);
    } else if (drivertype == "IDM") {
        double a = ParseField<double>(cfg, "driverParams", "a").value_or(2.0);
        double b = ParseField<double>(cfg, "driverParams", "b").value_or(3.0);
        double s0 =ParseField<double>(cfg, "driverParams", "s0").value_or(5);
        double p = ParseField<double>(cfg, "driverParams", "p").value_or(0.2);
        double a_stdev = ParseField<double>(cfg, "driverParams", "a_stdev").value_or(0);
        double b_stdev = ParseField<double>(cfg, "driverParams", "b_stdev").value_or(0);
        double s0_stdev = ParseField<double>(cfg, "driverParams", "s0_stdev").value_or(0);
        double p_stdev = ParseField<double>(cfg, "driverParams", "p_stdev").value_or(0);
        factory_ = std::make_shared<CarFactoryImpl<decltype(&makeIdmUpdateFunc)>>(a, b, s0, p, a_stdev, b_stdev, s0_stdev, p_stdev, seed_, makeIdmUpdateFunc);
    } else {
        return std::unexpected("Valid driverType values are [\"Gipps\" and \"IDM\"]");
    }
    return {};
}

std::expected<void, std::string> Parser::parseHighway(YAML::Node hwyNode){
    
    // If the flow is specified in the lane, parse and use that.

    if (!hwyNode){
        return std::unexpected("Must provide a non-null highway node");
    } 
    YAML::Node laneNode = hwyNode["lanes"];
    if (!laneNode){
        return std::unexpected("Must provide a list of lanes with Flow generation and x values.");
    }

    std::vector<std::pair<size_t, FlowGenerator>> flows;
    std::unordered_set<size_t> lanePositions;
    
    double bias = ParseField<double>(hwyNode, "parameters", "bias").value_or(0.2);
    double changePressure = ParseField<double>(hwyNode, "parameters", "changePressure").value_or(0.2);
    double switchThreshold = ParseField<double>(hwyNode, "parameters", "switchThreshold").value_or(1600);

    std::unique_ptr<LaneInfo> lanes = std::make_unique<LaneInfo>(bias, changePressure, switchThreshold);
    auto rng = std::make_shared<RngEngine>(std::mt19937(seed_));
    for (const YAML::Node& node : laneNode) {
        
        double start = ParseField<double>(node, "start").value_or(0);
        double end = ParseField<double>(node, "end").value_or(1000);
        size_t position = ParseField<double>(node, "position").value_or(0);

        std::optional<FlowGenerator> generator;
        if (node["flow"]){ // Flow can be omitted and wll be set to a default flow of zero
            double rate = ParseField<double>(node, "flow", "rate").value_or(100);
            double v0 = ParseField<double>(node, "flow", "v0").value_or(20);
            double vdes = ParseField<double>(node, "flow", "vdes").value_or(25);
            double v0_stdev = ParseField<double>(node, "flow", "v0_stdev").value_or(0);
            double vdes_stdev=ParseField<double>(node, "flow", "vdes_stdev").value_or(0);
            generator = std::make_optional<FlowGenerator>(rate, start, factory_, dt_, rng);
            generator->setRng(
                std::make_shared<NormalDistribution>(v0, v0_stdev),
                std::make_shared<NormalDistribution>(vdes, vdes_stdev),
                std::make_shared<UniformDistribution>(0, 1) // Ensures rate is correctly hit. 
            );
        }
        // Store values for highway ctor 
        flows.push_back({position, generator.value_or(FlowGenerator())});
        lanes->addSegment(start, end, position);
        lanePositions.insert(position);
    }

    // Make correct highway depending on highway type
    if (highwayType_ == "cpu"){
        highway_ = std::make_shared<CpuHighway>(lanePositions.size(), flows, std::move(lanes));
    } else {
        return std::unexpected(std::format("{} not valid: No other highway implementation implemented", highwayType_));
    }

    return {};
}


// Put all the parsing together
std::expected<SimulatorInputs, std::string> ContinuousParser::parse() {
    return parseGeneral(cfg_["jobinfo"]).and_then([this](){return parseCarFactory(cfg_["cars"]);})
                         .and_then([this](){return parseHighway(cfg_["highway"]);})
                         .and_then([this](){return parseInitialState(cfg_["inital state"], {});})
                         .transform([this](){return SimulatorInputs{std::move(logger_), highway_, totaltime_, 0.0, dt_, thinning_, jobname_, checkpoints_};});

}

// Takes in the previous config node to get 
std::expected<void, std::string> CheckpointedParser::parseGeneral(YAML::Node prevConfigNode){
    // Need to fill in: Highway type, dt, thinning, jobname, checkpoints, end time

    auto curCfgNode = ParseField<YAML::Node>(cfg_, "jobinfo");

    if (!curCfgNode){
        return std::unexpected("Missing \"jobinfo\" field in config file");
    }
    // The logging needs to defined in the current. Would be nice to mix andmatch: 
    auto jobinfo =  parseJobName(*curCfgNode).and_then([this, curCfgNode](){return parseLogger(*curCfgNode);});
    if (!jobinfo){return jobinfo;}
    // The total time the sim will run for is the "time" of the current config node
    totaltime_ = ParseField<double>(*curCfgNode, "time").value_or(100.0);
    dt_ = parseWithBackup<double>(*curCfgNode, prevConfigNode, "timestep").value_or(1.0);
    seed_ = parseWithBackup<uint64_t>(*curCfgNode, prevConfigNode, "seed").value_or(0);
    thinning_ = std::max(parseWithBackup<int>(*curCfgNode, prevConfigNode, "thinning").value_or(1), 1);
    highwayType_ = parseWithBackup<std::string>(*curCfgNode, prevConfigNode, "highway-type").value_or("cpu");
    return {};
}

std::expected<YAML::Node, std::string> CheckpointedParser::getPreviousConfig(YAML::Node jobinfo){
    auto prevLogType = ParseField<std::string>(jobinfo, "previous",  "logtype");
    if (!prevLogType){
        return std::unexpected(std::format("Unable to parse previous job type: {}", prevLogType.error()));
    }
    previousConfigType_ = *prevLogType;
    if (previousConfigType_ == "file" or previousConfigType_ == "time-series"){
        return ParseField<std::string>(jobinfo, "previous", "logdir").and_then(findYamlFile);
    } else if (previousConfigType_ == "test" or previousConfigType_ == "db"){
        return ParseField<std::string>(jobinfo, "previous", "jobname").and_then([this](auto name){
            return findYamlDatabase(name, previousConfigType_ == "test");
        });
    } else {
        return std::unexpected(std::format("Unable to find or invalid previous log type: {}", previousConfigType_));
    }
}

std::expected<YAML::Node, std::string> CheckpointedParser::findYamlFile(std::string filepath){
    auto yaml_files = std::filesystem::directory_iterator(filepath) | std::views::filter([](const auto& e) {
        return (e.path().extension() == ".yaml" || e.path().extension() == ".yml") && (e.path().filename() != "environment.yml");
    });
    
    try {
        return YAML::LoadFile(yaml_files.begin()->path().string());
    }
    catch(const std::exception& e){
        return std::unexpected(e.what());
    }
}

std::expected<YAML::Node, std::string> CheckpointedParser::findYamlDatabase(std::string jobname, bool useTestDB){

    return DBReader(useTestDB).queryJobs(jobname).and_then(
        [](const JobData& jobdata) -> std::expected<YAML::Node, std::string>{
            try {
                return YAML::Load(jobdata.cfgPath_.c_str());
            } catch(const std::exception& e) {
                return std::unexpected("Error parsing yaml: " + std::string(e.what()));
            }
        }
    );    
}

std::expected<void, std::string> CheckpointedParser::parseInitialState(YAML::Node initialState, const std::vector<double>& validCheckpoints){

    return ParseField<double>(cfg_, "jobinfo", "initial-timestamp").and_then(
        [this, initialState, &validCheckpoints](double t) -> std::expected<void, std::string> {
            initialTimestamp_ = t; // Save initial timestamp
            if (std::ranges::find(validCheckpoints, t) == validCheckpoints.end()){
                return std::unexpected(std::format("{} is not a valid checkpoint. Valid checkpoints are {}", t, validCheckpoints));
            }
            std::unique_ptr<InitialStateGenerator> gen;
            if (previousConfigType_ == "file"){
                gen =  std::make_unique<IndividualFileState>(initialState["logdir"].as<std::string>());
            } else if (previousConfigType_ == "time-series"){
                gen = std::make_unique<TimeSeriesFileState>(initialState["logdir"].as<std::string>());
            } else if (previousConfigType_ == "db" || previousConfigType_ == "test") {
                gen = std::make_unique<DatabaseState>(initialState["jobname"].as<std::string>(), previousConfigType_ == "test");
            } else {
                return std::unexpected("Invalid previous log type: " + previousConfigType_);
            }
            return gen->populateHighway(highway_, t, factory_);
        }
    );
}

// Checkpointed Parser
std::expected<SimulatorInputs, std::string> CheckpointedParser::parse() {

    auto prevNode = ParseField<YAML::Node>(cfg_, "jobinfo").and_then([this](auto node){return getPreviousConfig(node);});
    if (!prevNode){
        return std::unexpected(std::format("Unable to find config file from previous job: {}", prevNode.error()));
    } else {
        YAML::Node prevConfig = prevNode.value();
        checkpoints_ = ParseField<std::vector<double>>(cfg_, "jobinfo",  "checkpoints").value_or({});
        std::vector<double> prevCheckpoints = ParseField<std::vector<double>>(prevConfig, "jobinfo", "checkpoints").value_or({});
        return prevNode.and_then([this](YAML::Node prev){return parseGeneral(prev["jobinfo"]);})
                       .and_then([this, prevConfig](){return parseCarFactory(prevConfig["cars"]);})
                       .and_then([this, prevConfig](){return parseHighway(prevConfig["highway"]);})
                       .and_then([this, prevConfig, &prevCheckpoints](){return parseInitialState(cfg_["jobinfo"]["previous"], prevCheckpoints);})
                       .transform([this](){return SimulatorInputs{std::move(logger_), highway_, totaltime_, initialTimestamp_, dt_, thinning_, jobname_, checkpoints_};});
    }
    
}
