/**
 * @brief Checkpoint Regression test. 
 * @note Rewritten by Claude
 * 
 */

#include <vector>
#include <meta>
#include <gtest/gtest.h>
#include <fstream>
#include "testUtil.hpp"
#include "sim/simulator.hpp"
#include "database/DBReader.hpp"
#include <concepts>
#include <optional>
#include <tuple>

 
namespace {
 
std::string name() {
    return ::testing::UnitTest::GetInstance()->current_test_info()->name();
}
}
 
using Snapshots = std::vector<TestUtil::XVTL>;
// A "run" is std::nullopt for the base job, or the checkpoint timestamp.
using Run = std::optional<int>;
 
template <class B>
concept CheckpointBackend = requires(YAML::Node& cfg, const std::string& test, Run run, int t) {
    { B::logtype } -> std::convertible_to<std::string_view>;
    { B::configPrefix(test) } -> std::same_as<std::string>;
    { B::configureBase(cfg, test) } -> std::same_as<void>;
    { B::configureCheckpoint(cfg, test, t) } -> std::same_as<void>;
    { B::snapshots(test, run, t) } -> std::same_as<Snapshots>;
    { B::prepare(test) } -> std::same_as<void>;
    { B::cleanup(test) } -> std::same_as<void>;
};
 
// ---------------------------------------------------------------- File
 
struct FileBackend {
    static constexpr std::string_view logtype = "File";
 
    static std::string dir(const std::string& test, Run run) {
        auto leaf = run ? std::format("checkpoint{}", *run) : std::string("base");
        return std::format("./checkpoint-test/{}/{}", test, leaf);
    }
    static std::string configPrefix(const std::string& test) {
        return std::format("checkpoint-{}", test);
    }
    static void configureBase(YAML::Node& cfg, const std::string& test) {
        cfg["jobinfo"]["jobname"] = "checkpoint-file-base";
        cfg["jobinfo"]["logtype"] = "file";
        cfg["jobinfo"]["logdir"] = dir(test, std::nullopt);
    }
    static void configureCheckpoint(YAML::Node& cfg, const std::string& test, int t) {
        cfg["jobinfo"]["logtype"] = "file";
        cfg["jobinfo"]["logdir"] = dir(test, t);
        cfg["jobinfo"]["previous"]["logdir"] = dir(test, std::nullopt);
    }
    static Snapshots snapshots(const std::string& test, Run run, int t) {
        Snapshots all;
        for (const auto& entry : std::filesystem::directory_iterator(dir(test, run))) {
            const auto& p = entry.path();
            if (p.extension() == ".csv" && p.filename() != "car_stats.csv") {
                getXVTFromFile(all, p);
            }
        }
        return all | std::views::filter([t](const auto& s) { return s.t == t; })
                   | std::ranges::to<std::vector>();
    }
    static void prepare(const std::string&) {}
    static void cleanup(const std::string& test) {
        TestUtil::conditionalFolderCleanup(std::format("./checkpoint-test/{}", test));
    }
};
 
// ---------------------------------------------------------------- Time series
 
struct TimeSeriesBackend {
    static constexpr std::string_view logtype = "TimeSeries";
 
    static std::string dir(const std::string& test, Run run) {
        auto leaf = run ? std::format("checkpoint{}", *run) : std::string("base");
        return std::format("./time-series/checkpoint-test/{}/{}", test, leaf);
    }
    static std::string configPrefix(const std::string& test) {
        return std::format("./time-series/checkpoint-{}", test);
    }
    static void configureBase(YAML::Node& cfg, const std::string& test) {
        cfg["jobinfo"]["jobname"] = "checkpoint-ts-base";
        cfg["jobinfo"]["logtype"] = "time-series";
        cfg["jobinfo"]["logdir"] = dir(test, std::nullopt);
    }
    static void configureCheckpoint(YAML::Node& cfg, const std::string& test, int t) {
        cfg["jobinfo"]["logtype"] = "time-series";
        cfg["jobinfo"]["logdir"] = dir(test, t);
        cfg["jobinfo"]["previous"]["logdir"] = dir(test, std::nullopt);
    }
    static Snapshots snapshots(const std::string& test, Run run, int t) {
        std::filesystem::path csv =
            std::filesystem::path(dir(test, run)) / std::format("time_{:.3f}.csv", double(t));
        std::ifstream in(csv);
        if (!in) {
            std::println("Error opening {}: {}", csv.string(), std::strerror(errno));
            return {};
        }
 
        Snapshots result;
        std::string line;
        std::getline(in, line);  // header
        while (std::getline(in, line)) {
            auto data = line | std::views::split(',')
                | std::views::transform([](auto part) {
                      std::string_view sv(part.begin(), part.end());
                      double d{};
                      std::from_chars(sv.data(), sv.data() + sv.size(), d);
                      return d;
                  })
                | std::ranges::to<std::vector>();
            // data = [id, x, v, l]
            result.push_back(TestUtil::XVTL{data[1], data[2], double(t), int(data[3])});
        }
        return result;
    }
    static void prepare(const std::string&) {
        std::filesystem::create_directories("./time-series/");
    }
    static void cleanup(const std::string& test) {
        TestUtil::conditionalFolderCleanup(std::format("./time-series/checkpoint-test/{}/", test));
    }
};
 
// ---------------------------------------------------------------- Database
 
struct DatabaseBackend {
    static constexpr std::string_view logtype = "Database";
 
    static std::string job(const std::string& test, Run run) {
        return test + (run ? "-checkpoint" : "-base");
    }
    static std::string configPrefix(const std::string& test) {
        return std::format("database-checkpoint-{}", test);
    }
    static void configureBase(YAML::Node& cfg, const std::string& test) {
        cfg["jobinfo"]["jobname"] = job(test, std::nullopt);
        cfg["jobinfo"]["logtype"] = "test";
    }
    static void configureCheckpoint(YAML::Node& cfg, const std::string& test, int t) {
        cfg["jobinfo"]["jobname"] = job(test, t);
        cfg["jobinfo"]["logtype"] = "test";
        cfg["jobinfo"]["previous"]["jobname"] = job(test, std::nullopt);
    }
    static Snapshots snapshots(const std::string& test, Run run, int t) {
        DBReader reader(true);
        auto raw = reader.queryData(job(test, run), std::nullopt, std::nullopt, t, t);
        if (!raw || raw->snapshots_.empty()) {
            std::println("Error querying t = {}: {}", t, raw ? "No snapshots" : raw.error());
            return {};
        }
        Snapshots result;
        for (const Snapshot& s : raw->snapshots_[0]) {
            result.push_back(TestUtil::XVTL(s.x_, s.v_, t, s.l_));
        }
        return result;
    }
    // Delete only this test's jobs, never the whole DB.
    static void prepare(const std::string& test) {
        DBReader reader(true);
        auto _ = reader.deleteJob(job(test, std::nullopt));
        _ = reader.deleteJob(test + "-checkpoint");
    }
    static void cleanup(const std::string& test) {
        DBReader reader(true);
        EXPECT_TRUE(reader.deleteJob(job(test, std::nullopt)));
        EXPECT_TRUE(reader.deleteJob(test + "-checkpoint"));
    }
};
 
// ---------------------------------------------------------------- Shared fixture
 
template <CheckpointBackend Backend>
class CheckpointTest : public ::testing::Test {
protected:
    static std::string baseConfigPath() { return Backend::configPrefix(name()) + "-base.yaml"; }
    static std::string checkpointConfigPath() { return Backend::configPrefix(name()) + ".yaml"; }
 
    void SetUp() override {
        Backend::prepare(name());
 
        YAML::Node cfg = TestUtil::getConfigNode_3Lane();

        // Heterogeneous traffic parameters
        cfg["cars"]["driverParams"]["a_stdev"] = 0.1;
        cfg["cars"]["driverParams"]["b_stdev"] = 0.2;
        cfg["cars"]["driverParams"]["bmax_stdev"] = 0.2;
        cfg["cars"]["driverParams"]["p_stdev"] = 0.02;

        // Variable Flow parameters
        for (YAML::Node lane : cfg["highway"]["lanes"]){
            lane["flow"]["v0_stdev"] = 0.05;
            lane["flow"]["vdes_stdev"] = 0.2;
        }

        Backend::configureBase(cfg, name());
        cfg["jobinfo"]["checkpoints"] = YAML::Load("[300, 600]");
        TestUtil::configToFile(cfg, baseConfigPath());
 
        auto result = Traffic::Simulate(baseConfigPath());
        ASSERT_TRUE(result) << result.error();
    }
 
    void TearDown() override {
        TestUtil::conditionalFileCleanup(baseConfigPath());
        TestUtil::conditionalFileCleanup(checkpointConfigPath());
        Backend::cleanup(name());
    }
 
    std::expected<void, std::string> runFromCheckpoint(int t) {
        YAML::Node cfg;
        cfg["jobinfo"]["jobname"] = std::format("t={}", t);
        cfg["jobinfo"]["type"] = "checkpointed";
        cfg["jobinfo"]["highway"] = "cpu";
        cfg["jobinfo"]["time"] = 900;  // end time
        cfg["jobinfo"]["initial-timestamp"] = t;
        Backend::configureCheckpoint(cfg, name(), t);
        cfg["jobinfo"]["previous"]["logtype"] = cfg["jobinfo"]["logtype"].as<std::string>();
        TestUtil::configToFile(cfg, checkpointConfigPath());
        return Traffic::Simulate(checkpointConfigPath());
    }
 
    static Snapshots sorted(Snapshots s) {
        // Lane breaks ties between cars at the same x.
        std::ranges::sort(s, [](const auto& a, const auto& b) {
            return std::tie(a.x, a.l) < std::tie(b.x, b.l);
        });
        return s;
    }
 
    void evaluateCheckpoint(int t) {
        auto simResult = runFromCheckpoint(t);
        ASSERT_TRUE(simResult) << simResult.error();
 
        auto base = sorted(Backend::snapshots(name(), std::nullopt, 900));
        auto checkpoint = sorted(Backend::snapshots(name(), t, 900));
        ASSERT_FALSE(base.empty());  // otherwise two failed reads would "match"
        ASSERT_EQ(base.size(), checkpoint.size());
 
        for (auto [a, b] : std::views::zip(base, checkpoint)) {
            static constexpr auto ctx = std::meta::access_context::current();
            template for (constexpr auto m : std::define_static_array(
                              std::meta::nonstatic_data_members_of(^^TestUtil::XVTL, ctx))) {
                SCOPED_TRACE(std::meta::identifier_of(m));
                EXPECT_EQ(a.[:m:], b.[:m:]);
            }
        }
    }
};
 
struct BackendNames {
    template <class B>
    static std::string GetName(int) { return std::string(B::logtype); }
};
 
using Backends = ::testing::Types<FileBackend, TimeSeriesBackend, DatabaseBackend>;
TYPED_TEST_SUITE(CheckpointTest, Backends, BackendNames);
 
TYPED_TEST(CheckpointTest, Start300) { this->evaluateCheckpoint(300); }
 
TYPED_TEST(CheckpointTest, Start600) { this->evaluateCheckpoint(600); }
 
TYPED_TEST(CheckpointTest, InvalidStart) {
    auto result = this->runFromCheckpoint(450);
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error(),
              std::format("{:.3f} is an invalid checkpoint timestamp. Valid checkpoints are {}",
                          450.0, std::array{300, 600, 900}));
}
