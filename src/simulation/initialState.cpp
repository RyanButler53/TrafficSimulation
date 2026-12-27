/**
 * @file initialState.cpp
 * @author Ryan Butler (rmbutler@outlook.com)
 * @brief Implements populateHighway for the derived classes of the InitialStateGenerator
 * @version 0.1
 * @date 2026-09-27
 * 
 * @copyright Copyright (c) 2026
 * 
 */

#include <ranges>
#include <vector>
#include <fstream>
#include <filesystem>
#include <cerrno>
#include <cstring>
#include <charconv>
#include <system_error>
#include <meta>
#include <database/DBReader.hpp>

#include "sim/initialState.hpp"

// File State utility functions

std::expected<std::unordered_map<size_t, FileState::Metadata>, std::string> FileState::getCarMetadata(std::filesystem::path csv, std::unordered_set<size_t>&& ids){
    std::unordered_map<size_t, FileState::Metadata> followData;
    std::string line;
    std::ifstream in(csv);
    if (!in.good()){
        return std::unexpected(std::format("Error opening {}: {}", csv.string(), std::strerror(errno))); 
    }

    std::getline(in, line);
    while (std::getline(in, line))
    {
        std::vector<double> data = line | std::views::split(',') 
        | std::views::transform([](auto part){
            std::string_view sv(part.begin(), part.end());
            double d{};
            std::from_chars(sv.data(), sv.data() + sv.size(), d);
            return d;
            }) 
        | std::ranges::to<std::vector>();
        if (data.size() != 6) 
            return std::unexpected(std::format("Expected 6 values per CSV row, got {}", data.size()));

        // [id, a, b, c, p, vdes]
        size_t id(data[0]);
        if (ids.contains(id)){
            FileState::Metadata follow{.a = data[1], .b = data[2], .c = data[3], .p = data[4], .vdes = data[5]};
            followData.insert({id, follow});
            ids.erase(id);
        }
    }
    if (ids.empty()){
        return followData;
    } else {
        return std::unexpected(std::format("Metadata for Car IDs {} not found in stats csv!",  ids));
    }
}

void FileState::populateHighway(const std::unordered_map<size_t, FileState::Metadata>& metadata, 
                                const std::unordered_map<size_t, FileState::SnapshotData>& snapshots,
                                std::shared_ptr<CarFactory> factory,
                                std::shared_ptr<Highway> hwy,
                                double t){
    
    // Sort the metadata and snapshot data by id. Could make the data structures maps initially and skip the expensive sort
    std::vector<size_t> ids = metadata | std::ranges::to<std::map>() | std::views::keys  | std::ranges::to<std::vector>();
    std::vector<FileState::Metadata> meta = metadata | std::ranges::to<std::map>() | std::views::values | std::ranges::to<std::vector>();
    std::vector<FileState::SnapshotData> snap = snapshots | std::ranges::to<std::map>() | std::views::values | std::ranges::to<std::vector>();

    // Need ID. Where do we get ID from? 
    for (auto [id, followData, snapshot] : std::views::zip(ids, meta, snap)){
        Car c = factory->makeCar(id, snapshot.x, snapshot.v, followData.vdes, t, followData.a, followData.b, followData.c, followData.p);
        hwy->addCar(std::move(c), snapshot.lane);
    }

}

CarFactoryState  FileState::getCarFactoryState(std::string path){
    YAML::Node checkpt = YAML::LoadFile(path);
    YAML::Node factory = checkpt["car-factory"];

    CarFactoryState state;
    static constexpr auto ctx = std::meta::access_context::current();
    template for (constexpr std::meta::info field : std::define_static_array(std::meta::nonstatic_data_members_of(^^CarFactoryState, ctx))){
        using Field_t = typename [:std::meta::type_of(field):];
        state.[:field:] = factory[std::meta::identifier_of(field)].as<Field_t>();
    }
    return state;
}

std::map<std::pair<size_t, double>, FlowGeneratorState> FileState::getFlowGeneratorStates(std::string path){
    YAML::Node checkpt = YAML::LoadFile(path);
    YAML::Node flowGenerators = checkpt["flow-generators"];
    constexpr auto ctx = std::meta::access_context::current();
    std::map<std::pair<size_t, double>, FlowGeneratorState>  generatorStates;
    for (YAML::Node generator : flowGenerators){
        FlowGeneratorState genState;
        template for (constexpr std::meta::info field : std::define_static_array(std::meta::nonstatic_data_members_of(^^FlowGeneratorState, ctx))){
            using Field_t = typename [:std::meta::type_of(field):];
            genState.[:field:] = generator[std::meta::identifier_of(field)].as<Field_t>();
        }
        size_t lane = generator["lane"].as<size_t>();
        double x = generator["position"].as<size_t>();
        generatorStates.insert({{lane, x}, genState});
    }
    return generatorStates;
}

void FileState::setFlowGeneratorState(std::shared_ptr<Highway> highway, std::string filepath){
    auto flowGenStates = FileState::getFlowGeneratorStates(filepath);
    for (auto [id, state] : flowGenStates){
        auto [lane, x] = id;
        highway->setFlowGeneratorRng(lane, x, state);
    }
}

std::expected<std::vector<double>, std::string> FileState::getValidCheckpoints(std::string folder){
    std::vector<double> checkpoints;
    for (auto checkpoint : std::filesystem::directory_iterator(std::format("{}/checkpoints", folder))){
        std::string str = checkpoint.path().filename().string();
        std::string_view sv(str.begin() + 13, str.end() - 4);
        double time{};
        auto [_, ec] = std::from_chars(sv.data(), sv.data() + sv.size(), time);
        if (ec != std::errc{}){
            return std::unexpected(std::format("Error converting string: {}", sv));
        }
        checkpoints.push_back(time);
    }
    std::ranges::sort(checkpoints);
    return checkpoints;
}


// INDIVIDUAL FILE STATE IMPLEMENTATION

IndividualFileState::IndividualFileState(std::filesystem::path directory):folder_{directory}{}

std::expected<void, std::string> IndividualFileState::populateHighway(std::shared_ptr<Highway> highway, double t, std::shared_ptr<CarFactory> factory){

    auto csvFiles = std::filesystem::directory_iterator(folder_) 
                | std::views::filter([](const auto& e) {
        return (e.path().extension() == ".csv") && (e.path().filename() != "car_stats.csv");
    }) | std::views::transform([](auto entry){return entry.path();})
       | std::ranges::to<std::vector>();
    // Store a map of the car IDs that are somewhere on the highway at time t
    for (const std::filesystem::path& snapshotCsv : csvFiles){
        std::ifstream in(snapshotCsv);
        if (!in.good()){
            return std::unexpected(std::format("Error opening {}: {}", snapshotCsv.string(), std::strerror(errno)));
        }
        std::string line;
        std::getline(in, line); // eat the first line
        while(std::getline(in, line)){
            auto data = line | std::views::split(',') 
            | std::views::transform([](auto part){
                std::string_view sv(part.begin(), part.end());
                double d{};
                std::from_chars(sv.data(), sv.data() + sv.size(), d);
                return d;
                }) 
            | std::ranges::to<std::vector>();
            // data = [x, v, t, l]
            double time = data[2];
            int lane = int(data[3]);
            if (time == t){
                size_t id;
                std::string fname = snapshotCsv.filename().string();
                std::string_view sv(fname.begin()+3, fname.end()-4);
                std::from_chars(sv.data(), sv.data()+sv.size(), id);
                FileState::SnapshotData snap {.x = data[0], .v = data[1], .lane =lane};
                m_cars.insert({id, snap});
                break;
            } else if (time > t){
                break;
            }
        }
    }

    // Have a map of the X, V, T positions for all valid IDs. Now need to parse the Car Metadata fields. 
    std::unordered_set<size_t> keys = m_cars | std::views::keys | std::ranges::to<std::unordered_set>();

    // Checkpoint data: Files are located in folder/checkpoints/checkpoint
    std::string fpath = std::format("{}/checkpoints/checkpoint_t={:.3f}.yml", folder_, t);
    if (!std::filesystem::exists(fpath)){
        auto cpoints = FileState::getValidCheckpoints(folder_);
        if (!cpoints){ return std::unexpected(cpoints.error()); }
        return std::unexpected(std::format("{:.3f} is an invalid checkpoint timestamp. Valid checkpoints are {}", t, *cpoints));
    }
    factory->restoreState(FileState::getCarFactoryState(fpath));

    return FileState::getCarMetadata(folder_ / "car_stats.csv", std::move(keys))
        .transform([this, factory, highway, t](auto metadata) { FileState::populateHighway(metadata, m_cars, factory, highway, t); })
        .transform([highway, fpath]() { FileState::setFlowGeneratorState(highway, fpath); });
}

// TIME SERIES IMPLEMENTATION

TimeSeriesFileState::TimeSeriesFileState(std::filesystem::path directory):folder_{directory}{}

std::expected<void, std::string> TimeSeriesFileState::populateHighway(std::shared_ptr<Highway> highway, double t, std::shared_ptr<CarFactory> factory){
    auto csv = std::ranges::find_if(std::filesystem::directory_iterator(folder_),
    [t](const auto& e){
        std::string file = e.path().filename().string();
        if (file.substr(0, 5) != "time_"){
            return false;
        } else {
            std::string str = file.substr(5);
            std::string_view sv(str.begin(), str.end());
            double time{};
            std::from_chars(sv.data(), sv.data() + sv.size(), time);
            return time == t;
        }
    });
    if (csv == std::filesystem::directory_iterator{}){
        return std::unexpected(std::format("Unable to find a csv with the timestamp {}", t));
    }

    std::ifstream in(csv->path());
    if (!in.good()){
        return std::unexpected(std::format("Error opening {}: {}", csv->path().string(), std::strerror(errno)));
    }

    std::unordered_map<size_t, FileState::SnapshotData> cars;
    std::string line;
    std::getline(in, line); // eat the first line
    while(std::getline(in, line)){
        auto data = line | std::views::split(',') 
        | std::views::transform([](auto part){
            std::string_view sv(part.begin(), part.end());
            double d{};
            std::from_chars(sv.data(), sv.data() + sv.size(), d);
            return d;
            }) 
        | std::ranges::to<std::vector>();
        // data = [id, x, v, l]
        size_t id(data[0]);
        FileState::SnapshotData snap {.x = data[1], .v = data[2], .lane =int(data[3])};
        cars.insert({id, snap});
    }
    std::string fpath = std::format("{}/checkpoints/checkpoint_t={:.3f}.yml", folder_, t);
    if (!std::filesystem::exists(fpath)){
        auto cpoints = FileState::getValidCheckpoints(folder_);
        if (!cpoints){ return std::unexpected(cpoints.error()); }
        return std::unexpected(std::format("{:.3f} is an invalid checkpoint timestamp. Valid checkpoints are {}", t, *cpoints));
    }
    factory->restoreState(FileState::getCarFactoryState(fpath));

    std::unordered_set<size_t> keys = cars | std::views::keys | std::ranges::to<std::unordered_set>();
    return FileState::getCarMetadata(folder_ / "car_stats.csv", std::move(keys)).transform([cars, factory, highway, t](auto metadata){
        FileState::populateHighway(metadata, cars, factory, highway, t);
    }).transform([highway, fpath]() { FileState::setFlowGeneratorState(highway, fpath); });
}

// DATABASE IMPLEMENTATION

DatabaseState::DatabaseState(std::string jobname, bool useTestDB):
    jobname_{jobname}, useTestDB_{useTestDB}{}

std::expected<void, std::string> DatabaseState::populateHighway(std::shared_ptr<Highway> highway, double t, std::shared_ptr<CarFactory> factory) {

    DBReader reader(useTestDB_);
    std::expected<TimeSeries, std::string> snapshots = reader.queryData(jobname_, std::nullopt, std::nullopt, t, t);
    if (!snapshots or snapshots->snapshots_.size() == 0 or snapshots->timestamps_.size()!= 1){
        return std::unexpected("Error getting snapshots");
    }
    std::expected<std::vector<CarMetadata>, std::string> metadata = reader.queryCars(jobname_);
    if (!metadata){
        return std::unexpected(std::format("Error getting metadata: {}", metadata.error()));
    }

    std::expected<std::vector<double>, std::string> timestamps = reader.queryValidCheckpoints(jobname_);
    if (!timestamps){return std::unexpected(std::format("Error getting valid checkpoints: {}", timestamps.error()));}
    if (!std::ranges::contains(*timestamps, t)) {
        return std::unexpected(std::format("{:.3f} is an invalid checkpoint timestamp. Valid checkpoints are {}", t, *timestamps));
    }
    std::unordered_map<size_t, FileState::Metadata> carMeta;
    std::unordered_map<size_t, FileState::SnapshotData> snapshotData;
    for (const Snapshot& snap : snapshots->snapshots_[0]){
        // grab the metadata from each 
        size_t id = static_cast<size_t>(snap.id_);
        const CarMetadata& cm = metadata->at(id);
        carMeta.insert({id, FileState::Metadata{cm.model_.a_, cm.model_.b_, cm.model_.c_, cm.politeness_, cm.vDes_}});
        snapshotData.insert({id, FileState::SnapshotData{snap.x_, snap.v_, snap.l_}});
    }
    if (carMeta.size() != snapshots->snapshots_[0].size()){
        return std::unexpected(std::format("Metadata map is not the same size as snapshots! {}, {}", carMeta.size(), snapshots->snapshots_[0].size()));
    }

    // How do we get the Car Factory state? And the Flow Generator state? 
    // If the initial states of factory are incorrect? 
    return reader.queryCheckpoint(jobname_, t).transform([factory, highway, &carMeta, &snapshotData, t](Checkpoint checkpoint){
        factory->restoreState(checkpoint.factoryState_);
        for (auto& [pos, generatorState] : checkpoint.flowStates_){
            auto [lane, x] = pos;
            highway->setFlowGeneratorRng(lane, x, generatorState);
        }
        FileState::populateHighway(carMeta, snapshotData, factory, highway, t);

    });

}

