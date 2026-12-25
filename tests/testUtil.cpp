
#include "testUtil.hpp"
#include <fstream>
#include <ranges>
#include <format>
#include <optional>
#include "database/databaseInit.hpp"

namespace TestUtil{

YAML::Node getConfigNode() {
    YAML::Node cfg;
    cfg["jobinfo"]["type"] = "continuous";
    cfg["jobinfo"]["time"] = 150;
    cfg["jobinfo"]["timestep"] = 1;

    // Driver params (From traffic flow book example)
    cfg["cars"]["driverType"] = "Gipps";
    cfg["cars"]["driverParams"]["a"] = 1.981;
    cfg["cars"]["driverParams"]["b"] = -2.8955;
    cfg["cars"]["driverParams"]["bmax"] = -5.505;
    cfg["cars"]["driverParams"]["p"] = 0.2;

    // ["cars"]Homogeneous traffic
    cfg["cars"]["driverParams"]["a_stdev"] = 0;
    cfg["cars"]["driverParams"]["a_stdev"] = 0;
    cfg["cars"]["driverParams"]["bmax_stdev"] = 0;
    cfg["cars"]["driverParams"]["p_stdev"] = 0;


    cfg["highway"]["lanes"];
    YAML::Node lane1, lane2;

    lane1["flow"]["rate"] = 800;
    lane1["flow"]["v0"] = 20;
    lane1["flow"]["vdes"] = 35;
    lane1["start"] = 0;
    lane1["end"] = 2000;
    lane1["position"]  = 0;

    lane2["flow"]["rate"] = 400;
    lane2["flow"]["v0"] = 0;
    lane2["flow"]["vdes"] = 38;
    lane2["start"] = 0;
    lane2["end"] = 2000;
    lane2["position"]  = 1;

    cfg["highway"]["lanes"].push_back(lane1);
    cfg["highway"]["lanes"].push_back(lane2);

    return cfg;
}

// Gets the config node except for the log dir/log type fields. 
YAML::Node getConfigNode_3Lane() {
    YAML::Node cfg;
    cfg["jobinfo"]["jobname"] = "test-file";
    cfg["jobinfo"]["type"] = "continuous";
    cfg["jobinfo"]["time"] = 900; // 15 minutes
    cfg["jobinfo"]["timestep"] = 1;
    cfg["jobinfo"]["seed"] = 70;

    // Driver params (From traffic flow book example)
    cfg["cars"]["driverType"] = "Gipps";
    cfg["cars"]["driverParams"]["a"] = 1.981;
    cfg["cars"]["driverParams"]["b"] = -2.8955;
    cfg["cars"]["driverParams"]["bmax"] = -5.505;
    cfg["cars"]["driverParams"]["p"] = 0.2;

    // Homogeneous traffic
    cfg["cars"]["driverParams"]["a_stdev"] = 0.0;
    cfg["cars"]["driverParams"]["b_stdev"] = 0.0;
    cfg["cars"]["driverParams"]["bmax_stdev"] = 0.0;
    cfg["cars"]["driverParams"]["p_stdev"] = 0.0;

    // 3 lanes of traffic
    cfg["highway"]["lanes"];
    YAML::Node lane1, lane2, lane3;

    lane1["flow"]["rate"] = 200;
    lane1["flow"]["v0"] = 0;
    lane1["flow"]["vdes"] = 30;
    lane1["start"] = 0;
    lane1["end"] = 2000;
    lane1["position"]  = 0;

    lane2["flow"]["rate"] = 400;
    lane2["flow"]["v0"] = 30;
    lane2["flow"]["vdes"] = 35;
    lane2["start"] = 0;
    lane2["end"] = 2000;
    lane2["position"]  = 1;

    lane3["flow"]["rate"] = 450;
    lane3["flow"]["v0"] = 30;
    lane3["flow"]["vdes"] = 38;
    lane3["start"] = 0;
    lane3["end"] = 2000;
    lane3["position"]  = 2;

    cfg["highway"]["lanes"].push_back(lane1);
    cfg["highway"]["lanes"].push_back(lane2);
    cfg["highway"]["lanes"].push_back(lane3);

    return cfg;
}

void configToFile(YAML::Node cfg, std::string fname){
    YAML::Emitter cfgyaml;
    std::ofstream fileout(fname);
    cfgyaml << cfg;
    fileout << cfgyaml.c_str();
    fileout.close();
}


void clearDB() {
    auto _ = Database::clearDB(true);
}


void conditionalFileCleanup(std::string file){
    if (std::filesystem::exists(file)) std::filesystem::remove(file);
}
void conditionalFileCleanup(std::vector<std::string> files){
    for (const std::string& f : files){
        conditionalFileCleanup(f);
    }
}

void conditionalFolderCleanup(std::filesystem::path folder){
    if (std::filesystem::exists(folder)) std::filesystem::remove_all(folder);

}
void conditionalFolderCleanup(std::vector<std::filesystem::path> folders){
    for (const std::string& f : folders){
        conditionalFolderCleanup(f);
    }
}


std::optional<std::string> getXVTFromFile(std::vector<XVTL>& xvts, std::filesystem::path file){
    std::string line;
    std::ifstream in(file);
    if (!in.good()){
        return std::make_optional(std::format("Error opening file: {}", strerror(errno)));
    }
    std::getline(in, line); // eat the first header line
    while (std::getline(in, line)){
        std::vector<double> values;
        for (auto word : std::views::split(line, ',')) {
            std::string_view token{word};
            double r = -1;
            std::from_chars(token.begin(), token.begin() + token.size(), r);
            values.push_back(r);
        }
        if (values.size() < 4){
            return std::format("Not enough values found in file: {} {} Line: {}", file, values.size(), line);
            } else {
            xvts.push_back({values[0], values[1], values[2], int(values[3])});
        }
    }
    return std::nullopt;
}

/**
 * @brief Converts a directory of time series data into a mapping of id -> XVTL. Stores all timestamps
 * 
 * @param directory 
 * @return std::map<size_t, std::vector<XVTL>>  id -> snapshots
 */
std::optional<std::string> fromTimeSeries(std::filesystem::path directory, std::map<size_t, std::vector<XVTL>>& snapshots){
    snapshots.clear();
    for (std::filesystem::directory_entry file : std::filesystem::directory_iterator(directory)){
        std::string fname = file.path().filename().string();
        double t;
        try {
            t = std::stod(fname.substr(5, fname.size() - 3));
        } catch(const std::exception& _){
            // Exclude the stats and car metadata csvs
            continue;
        }
        
        std::ifstream in(file.path());
        if (!in.good()){
            return std::format("Error opening file: {}", std::strerror(errno));
        }

        std::string line;
        std::getline(in, line); // eat the first header line
        while (std::getline(in, line)){
            std::vector<double> values;
            for (auto word : std::views::split(line, ',')) {
                std::string_view token{word};
                double r = -1;
                std::from_chars(token.begin(), token.begin() + token.size(), r);
                values.push_back(r);
            }
            if (values.size() < 4){
                return std::format("Not enough values found in file: {} {} Line: {}", file.path(), values.size(), line);
            } else {
                size_t id(values[0]);
                if (!snapshots.contains(id)){
                    snapshots.insert({id, {}});
                }
                snapshots[id].push_back({values[1], values[2], t, int(values[3])});
            }
        }
    }
    return std::nullopt;
}

bool sortByTime(const XVTL& t1, const XVTL& t2){return t1.t < t2.t; };


}
