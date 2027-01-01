/**
 * @file environment.hpp
 * @author Ryan Butler
 * @brief Defines the Environment struct
 * @version 0.3
 * @date 2026-08-29
 * 
 * @copyright Copyright (c) 2026
 * 
 */

#pragma once
#include <vector>
#include "databaseTags.hpp"
#include <meta>

/**
 * @brief Defines the envrionment struct to be passed to the logger and created from the database
 * This struct is similar to the data in the input file but is only
 * about the road conditions. This struct is created by the Highway class
 * and is sent to the logger and sent to file or disk. 
 */

struct [[=DBTags::Table("environment")]] Environment {

    
    // tell that it needs to be in the database 
    struct [[=DBTags::Table("laneSegments")]] LaneSegment {
        [[=DBTags::Column("segmentStart")]] double start;
        [[=DBTags::Column("segmentEnd")]] double end;
        std::optional<double> rate;
        int position;

        bool operator==(const LaneSegment&) const = default;
    };


    [[=DBTags::skipMem]] std::vector<LaneSegment> segments_;
    [[=DBTags::skipMem]] std::vector<LaneSegment> emptySegments_;
    double x0;
    double xf;
    [[=DBTags::Column("numLanes")]] size_t nlanes;
};
