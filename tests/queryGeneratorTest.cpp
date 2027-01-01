// Test the Query Generator

#include "database/queryGenerator.hpp"
#include <gtest/gtest.h>
#include "shared/environment.hpp"
#include <vector>

TEST(QueryGen, Insert){

    Environment::LaneSegment seg {0, 100, 15.0, 2};
    Query q{
        "INSERT INTO laneSegments (jobid, segmentStart, segmentEnd, rate, position)\nVALUES ($1, $2, $3, $4, $5)",
        pqxx::params{0, seg.start, seg.end, seg.rate, seg.position}
    };

    QueryGenerator qgen;

    Query generated = qgen.insert(seg, std::vector<std::string>{"jobid"}, pqxx::params{0});
    EXPECT_EQ(q.queryStr_, generated.queryStr_);
    EXPECT_EQ(q.params_.size(), generated.params_.size());
}
