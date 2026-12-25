/**
 * @brief Checkpoint Regression test
 * 
 */

#include <vector>
#include <meta>
#include <gtest/gtest.h>
#include "testUtil.hpp"
#include "sim/simulator.hpp"


class FileCheckpoint : public ::testing::Test {

    // Checkpoints at 300 and 600. We need to see if the end result after 900 seconds is the same. 
    // Compare: Time Series vs File & DB. At Compare T = 0 start to T = 300 start to T = 600 start at t = 900
    protected:


    std::string name(){
        const auto* info = ::testing::UnitTest::GetInstance()->current_test_info();
        return info->name();
    }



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
        // Put each iundividual test in different folders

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
                auto xvtsResult = getXVTFromFile(fileValues, p);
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
    
        // How do we read the time at t = 900;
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

    void TearDown() override{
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

