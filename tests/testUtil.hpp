/**
 * @file testlib.hpp
 * @author Ryan Butler
 * @brief Testing utility functions
 * @version 0.1
 * @date 2026-06-03
 * 
 * @copyright Copyright (c) 2026
 * 
 */

#pragma once
#include "yaml-cpp/yaml.h"
#include <filesystem>


namespace TestUtil {

// Gets 2 lane config node
YAML::Node getConfigNode();

// 3 lane config node
YAML::Node getConfigNode_3Lane();


/**
 * @brief Clears out the test database. Pass through to Database::clearDB
 * 
 */
void clearDB();

/**
 * @brief Writes a config specified by a YAML node to the specified file
 * 
 * @param cfg config data
 * @param fname Filename to write to
 */
void configToFile(YAML::Node cfg, std::string fname);

/**
 * @brief Cleans up a file or vector of files if they exist
 * 
 * @param file File/files to remove
 */
void conditionalFileCleanup(std::string file);
void conditionalFileCleanup(std::vector<std::string> files);

/**
 * @brief Cleans up a file or vector of folders if they exist
 * 
 * @param file folder/folders to remove
 */
void conditionalFolderCleanup(std::filesystem::path folder);
void conditionalFolderCleanup(std::vector<std::filesystem::path> folders);

// Utility functions for querying File based data and struct to contain logged snapshots for analysis
struct XVTL{
    double x;
    double v;
    double t;
    int l;
};

std::optional<std::string> getXVTFromFile(std::vector<XVTL>& xvts, std::filesystem::path file);

/**
 * @brief Converts a directory of time series data into a mapping of id -> XVTL. Stores all timestamps
 * 
 * @param directory 
 * @return std::map<size_t, std::vector<XVTL>>  id -> snapshots
 */
std::optional<std::string> fromTimeSeries(std::filesystem::path directory, std::map<size_t, std::vector<XVTL>>& snapshots);

bool sortByTime(const XVTL& t1, const XVTL& t2);

} // namespace TestUtil
