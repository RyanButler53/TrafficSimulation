/**
 * @brief Checkpoint Regression test
 * 
 */

#include <vector>
#include <meta>
#include <gtest/gtest.h>
#include <fstream>
#include "testUtil.hpp"
#include "sim/simulator.hpp"
#include "database/DBReader.hpp"


namespace {
    std::string name(){
        const auto* info = ::testing::UnitTest::GetInstance()->current_test_info();
        return info->name();
    }
}

class FileCheckpoint : public ::testing::Test {

    protected:

    YAML::Node getCheckpointConfig(int t) {
        YAML::Node cfg;
        cfg["jobinfo"]["jobname"] = std::format("t={}", t);
        cfg["jobinfo"]["type"] = "checkpointed";
        cfg["jobinfo"]["highway"] = "cpu";
        cfg["jobinfo"]["time"] = 900; // end time? should be more explicit
        cfg["jobinfo"]["logtype"] = "file";
        cfg["jobinfo"]["logdir"] = std::format("./checkpoint-test/{}/checkpoint{}", name(), t);
        cfg["jobinfo"]["initial-timestamp"] = t;
    
        cfg["jobinfo"]["previous"]["logtype"] = "file";
        cfg["jobinfo"]["previous"]["logdir"] = std::format("./checkpoint-test/{}/base", name());
    
        return cfg;
    }

    void SetUp() override {
        // Run the Base 0->900 job
        YAML::Node fileLog = TestUtil::getConfigNode_3Lane();
        fileLog["jobinfo"]["jobname"] = "checkpoint-file-base";
        fileLog["jobinfo"]["logtype"] = "file";
        fileLog["jobinfo"]["logdir"] = std::format("./checkpoint-test/{}/base", name());
        fileLog["jobinfo"]["checkpoints"] =  YAML::Load("[300, 600]");
        std::string fname = std::format("checkpoint-{}-base.yaml", name());
        TestUtil::configToFile(fileLog, fname);
        ASSERT_TRUE(Traffic::Simulate(fname));
    }

    std::vector<TestUtil::XVTL> snapshotsAtTimestamp(std::filesystem::path folder, int t){
        std::vector<TestUtil::XVTL> fileValues;
        auto csvFiles = std::filesystem::directory_iterator(folder)
            | std::views::filter([](const auto& e) {
            return (e.path().extension() == ".csv") && (e.path().filename() != "car_stats.csv");
            }) | std::views::transform([](auto entry){return entry.path();})
            | std::ranges::to<std::vector>();
        for (std::filesystem::path p : csvFiles){
            getXVTFromFile(fileValues, p);
        }

        auto timestampFilter = [t](const TestUtil::XVTL& snapshot)->bool {return snapshot.t == t;};
        auto cmp = [](const TestUtil::XVTL& s1, const TestUtil::XVTL& s2){return s1.x < s2.x;};
        std::vector<TestUtil::XVTL> atTimestamp = fileValues | std::views::filter(timestampFilter) | std::ranges::to<std::vector>();
        std::ranges::sort(atTimestamp, cmp);
        return atTimestamp;
    }

    void evaluateCheckpoint(int t){
        YAML::Node checkpointConfig = getCheckpointConfig(t);
        std::string fname = std::format("checkpoint-{}.yaml",name());
        TestUtil::configToFile(checkpointConfig, fname);
    
        ASSERT_TRUE(Traffic::Simulate(fname));
    
        auto baseSim = snapshotsAtTimestamp(std::format("./checkpoint-test/{}/base", name()), 900);
        auto checkpt = snapshotsAtTimestamp(std::format("./checkpoint-test/{}/checkpoint{}", name(), t), 900);
        ASSERT_EQ(baseSim.size(), checkpt.size());
        for (auto [snapBase, snapCheckpt] : std::views::zip(baseSim, checkpt)){
            static constexpr auto ctx = std::meta::access_context::current();
            template for (constexpr auto m : std::define_static_array(std::meta::nonstatic_data_members_of(^^TestUtil::XVTL, ctx))){
                EXPECT_EQ(snapBase.[:m:], snapCheckpt.[:m:]);
            }
        }
    }

    void TearDown() override {
        TestUtil::conditionalFileCleanup(std::format("checkpoint-{}-base.yaml", name()));
        TestUtil::conditionalFileCleanup(std::format("checkpoint-{}.yaml", name()));
        TestUtil::conditionalFolderCleanup(std::format("./checkpoint-test/{}", name()));
    }
};

TEST_F(FileCheckpoint, Start300){
    evaluateCheckpoint(300);
}

TEST_F(FileCheckpoint, Start600){
    evaluateCheckpoint(600);
}

TEST_F(FileCheckpoint, InvalidStart){
    YAML::Node checkpointConfig = getCheckpointConfig(450);
    std::string fname = std::format("checkpoint-{}.yaml",name());
    TestUtil::configToFile(checkpointConfig, fname);
    std::expected<void, std::string> simResult = Traffic::Simulate(fname);
    ASSERT_FALSE(simResult);
    EXPECT_EQ(simResult.error(), std::format("{:.3f} is an invalid checkpoint timestamp. Valid checkpoints are {}", 450.0, std::array{300,600,900}));
}

class TimeSeriesCheckpoint : public ::testing::Test {

protected:
    YAML::Node getCheckpointConfig(int t) {
        YAML::Node cfg;
        cfg["jobinfo"]["jobname"] = std::format("t={}", t);
        cfg["jobinfo"]["type"] = "checkpointed";
        cfg["jobinfo"]["highway"] = "cpu";
        cfg["jobinfo"]["time"] = 900;
        cfg["jobinfo"]["logtype"] = "time-series";
        cfg["jobinfo"]["logdir"] = std::format("./time-series/checkpoint-test/{}/checkpoint{}", name(), t);
        cfg["jobinfo"]["initial-timestamp"] = t;

        cfg["jobinfo"]["previous"]["logtype"] = "time-series";
        cfg["jobinfo"]["previous"]["logdir"] = std::format("./time-series/checkpoint-test/{}/base", name());

        return cfg;
    }

    std::vector<TestUtil::XVTL> snapshotsAtTimestamp(std::filesystem::path folder, int t){
        std::vector<TestUtil::XVTL> fileValues;
        std::map<size_t, std::vector<TestUtil::XVTL>> snapshots;

        // File name is time_900.csv
        std::filesystem::path csv =  folder / std::format("time_{}.csv", t);

        std::ifstream in(csv);
        if (!in.good()){
            std::println("Error opening {}: {}", csv.string(), std::strerror(errno));
            return {};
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
            // data = [id, x, v, l]
            fileValues.push_back(TestUtil::XVTL{data[1], data[2], double(t), int(data[3])});
        }

        auto cmp = [](const TestUtil::XVTL& s1, const TestUtil::XVTL& s2){return s1.x < s2.x;};
        std::ranges::sort(fileValues, cmp);
        return fileValues;
    }

    void evaluateCheckpoint(int t){
        YAML::Node checkpointConfig = getCheckpointConfig(t);
        std::string fname = std::format("./time-series/checkpoint-{}.yaml",name());
        TestUtil::configToFile(checkpointConfig, fname);
    
        auto simResult = Traffic::Simulate(fname);
        ASSERT_TRUE(simResult) << simResult.error();
    
        auto baseSim = snapshotsAtTimestamp(std::format("./time-series/checkpoint-test/{}/base", name()), 900);
        auto checkpt = snapshotsAtTimestamp(std::format("./time-series/checkpoint-test/{}/checkpoint{}", name(), t), 900);
        ASSERT_EQ(baseSim.size(), checkpt.size());
        for (auto [snapBase, snapCheckpt] : std::views::zip(baseSim, checkpt)){
            static constexpr auto ctx = std::meta::access_context::current();
            template for (constexpr auto m : std::define_static_array(std::meta::nonstatic_data_members_of(^^TestUtil::XVTL, ctx))){
                EXPECT_EQ(snapBase.[:m:], snapCheckpt.[:m:]);
            }
        }
    }


    void SetUp() override {
        // Run the Base 0->900 job
        YAML::Node fileLog = TestUtil::getConfigNode_3Lane();
        fileLog["jobinfo"]["jobname"] = "checkpoint-ts-base";
        fileLog["jobinfo"]["logtype"] = "time-series";
        fileLog["jobinfo"]["logdir"] = std::format("./time-series/checkpoint-test/{}/base", name());
        fileLog["jobinfo"]["checkpoints"] =  YAML::Load("[300, 600]");
        std::filesystem::create_directories("./time-series");
        std::string fname = std::format("./time-series/checkpoint-{}-base.yaml", name());
        TestUtil::configToFile(fileLog, fname);
        auto result = Traffic::Simulate(fname);
        ASSERT_TRUE(result) << result.error();
    }

    void TearDown() override {
        TestUtil::conditionalFileCleanup(std::format("./time-series/checkpoint-{}-base.yaml", name()));
        TestUtil::conditionalFileCleanup(std::format("./time-series/checkpoint-{}.yaml", name()));
        TestUtil::conditionalFolderCleanup(std::format("./time-series/checkpoint-test/{}", name()));
    }

};

TEST_F(TimeSeriesCheckpoint, Start300){
    evaluateCheckpoint(300);
}

TEST_F(TimeSeriesCheckpoint, Start600){
    evaluateCheckpoint(600);
}

TEST_F(TimeSeriesCheckpoint, InvalidStart){
    YAML::Node checkpointConfig = getCheckpointConfig(450);
    std::string fname = std::format("./time-series/checkpoint-{}.yaml",name());
    TestUtil::configToFile(checkpointConfig, fname);
    std::expected<void, std::string> simResult = Traffic::Simulate(fname);
    ASSERT_FALSE(simResult);
    EXPECT_EQ(simResult.error(), std::format("{:.3f} is an invalid checkpoint timestamp. Valid checkpoints are {}", 450.0, std::array{300,600,900}));
}

// Database Test

class DatabaseCheckpoint : public ::testing::Test {

    protected:
        YAML::Node getCheckpointConfig(int t) {
            YAML::Node cfg;
            cfg["jobinfo"]["jobname"] = std::format("{}-checkpoint", name());
            cfg["jobinfo"]["type"] = "checkpointed";
            cfg["jobinfo"]["highway"] = "cpu";
            cfg["jobinfo"]["time"] = 900;
            cfg["jobinfo"]["logtype"] = "test";
            cfg["jobinfo"]["initial-timestamp"] = t;
    
            cfg["jobinfo"]["previous"]["logtype"] = "test";
            cfg["jobinfo"]["previous"]["jobname"] = std::format("{}-base", name());
    
            return cfg;
        }
    
        std::vector<TestUtil::XVTL> snapshotsAtTimestamp(std::string jobname, int t){
            DBReader reader(true);
            std::expected<TimeSeries, std::string> rawdata = reader.queryData(jobname, std::nullopt, std::nullopt, t, t);
            if (!rawdata){
                std::println("Error querying for raw data for t = {}: {}", t, rawdata.error());
                return {};
            } else if (rawdata->snapshots_.empty()) {
                std::println("Error querying for raw data for t = {}: No snapshots", t);
                return {};
            }
            
            std::vector<TestUtil::XVTL> result;
            std::transform(rawdata->snapshots_[0].begin(), rawdata->snapshots_[0].end(), std::back_inserter(result), [t](Snapshot snapshot){
                return TestUtil::XVTL(snapshot.x_, snapshot.v_, t, snapshot.l_);
            });
            return result;
        }
    
        void evaluateCheckpoint(int t){
            YAML::Node checkpointConfig = getCheckpointConfig(t);
            std::string fname = std::format("database-checkpoint-{}.yaml", name());
            TestUtil::configToFile(checkpointConfig, fname);
        
            auto simResult = Traffic::Simulate(fname);
            ASSERT_TRUE(simResult) << simResult.error();
        
            auto baseSim = snapshotsAtTimestamp(std::format("{}-base", name()), 900);
            auto checkpt = snapshotsAtTimestamp(std::format("{}-checkpoint", name()), 900);
            ASSERT_EQ(baseSim.size(), checkpt.size());
            for (auto [snapBase, snapCheckpt] : std::views::zip(baseSim, checkpt)){
                static constexpr auto ctx = std::meta::access_context::current();
                template for (constexpr auto m : std::define_static_array(std::meta::nonstatic_data_members_of(^^TestUtil::XVTL, ctx))){
                    EXPECT_EQ(snapBase.[:m:], snapCheckpt.[:m:]);
                }
            }
        }
    
        void SetUp() override {
            // Run the Base 0->900 job
            YAML::Node fileLog = TestUtil::getConfigNode_3Lane();
            fileLog["jobinfo"]["jobname"] = std::format("{}-base", name());
            fileLog["jobinfo"]["logtype"] = "test";
            fileLog["jobinfo"]["checkpoints"] =  YAML::Load("[300, 600]");
            std::string fname = std::format("database-checkpoint-{}-base.yaml", name());
            TestUtil::configToFile(fileLog, fname);

            // Clear out the database of the specific job names before and after the test. Do NOT clear the entire DB. 
            DBReader reader(true);
            auto _ = reader.deleteJob(std::format("{}-base", name()));
            _ = reader.deleteJob(std::format("{}-checkpoint", name()));
            // EXPECT_TRUE(deleteJob) << deleteJob.error();

            auto result = Traffic::Simulate(fname);
            ASSERT_TRUE(result) << result.error();
        }
    
        void TearDown() override {
            // Jobs
            DBReader reader(true);
            EXPECT_TRUE(reader.deleteJob(std::format("{}-base", name())));
            EXPECT_TRUE(reader.deleteJob(std::format("{}-checkpoint", name())));

            // Input Files
            TestUtil::conditionalFileCleanup(std::format("database-checkpoint-{}.yaml", name()));
            TestUtil::conditionalFileCleanup(std::format("database-checkpoint-{}-base.yaml", name()));
        }
    
    };
    
TEST_F(DatabaseCheckpoint, Start300){
    // The error is in the on the reading in of cars.
    // There is a simulation error. If there is a simulation error, then the ASSERTs should always fail
    // Maybe for these we need to check the DB status AND the assert to grab the error message? 

    evaluateCheckpoint(300);
}

TEST_F(DatabaseCheckpoint, Start600){
    evaluateCheckpoint(600);
}

TEST_F(DatabaseCheckpoint, InvalidStart){
    YAML::Node checkpointConfig = getCheckpointConfig(450);
    std::string fname = std::format("database-checkpoint-{}.yaml",name());
    TestUtil::configToFile(checkpointConfig, fname);
    std::expected<void, std::string> simResult = Traffic::Simulate(fname);
    ASSERT_FALSE(simResult);
    EXPECT_EQ(simResult.error(), std::format("{:.3f} is an invalid checkpoint timestamp. Valid checkpoints are {}", 450.0, std::array{300,600,900}));
}
