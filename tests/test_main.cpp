#include <iostream>
#include <cassert>
#include <chrono>
#include <thread>
#include <filesystem>
#include "src/core/timer_types.h"
#include "src/db/repository.h"
#include "src/db/sqlite3.h"
#include "src/core/timer_engine.h"
#include "src/core/app_controller.h"
#include "src/utils/updater.h"
#include "src/utils/platform_utils.h"

#define TEST_ASSERT(cond, msg) \
    do { \
        if (!(cond)) { \
            std::cerr << "[FAIL] " << msg << " (" << #cond << ") at line " << __LINE__ << std::endl; \
            return false; \
        } \
    } while(0)

namespace fs = std::filesystem;

bool TestDatabaseAndCategories() {
    std::cout << "[RUN] Testing Database and Category Management..." << std::endl;
    std::wstring testDb = L"test_yanlv.db";
    if (fs::exists("test_yanlv.db")) {
        fs::remove("test_yanlv.db");
    }

    auto& repo = yanlv::Repository::Instance();
    TEST_ASSERT(repo.Initialize(testDb), "Failed to initialize test DB");

    // 1. 验证默认分类
    auto cats = repo.GetAllCategories();
    TEST_ASSERT(!cats.empty(), "Categories should not be empty");
    TEST_ASSERT(cats[0].id == 1, "Default category ID should be 1");
    TEST_ASSERT(cats[0].name == L"未分类", "Default category name should be 未分类");

    // 2. 添加新分类
    int64_t catId = repo.AddCategory(L"算法刷题");
    TEST_ASSERT(catId > 1, "New category ID should be greater than 1");

    // 3. 重命名分类
    bool renamed = repo.UpdateCategoryName(catId, L"数据结构与算法");
    TEST_ASSERT(renamed, "Failed to rename category");
    TEST_ASSERT(repo.GetCategoryName(catId) == L"数据结构与算法", "Renamed category name mismatch");

    // 4. 测试删除分类
    // 4.1 默认未分类 (id=1) 绝不可删除
    TEST_ASSERT(!repo.DeleteCategory(1), "Default category (id=1) should never be deleted");

    // 4.2 添加一条属于 catId 的记录，验证删除分类后记录被安全迁移至 id=1
    yanlv::StudyRecord rec;
    rec.categoryId = catId;
    rec.startTime = 1700000000;
    rec.endTime = 1700001500;
    rec.plannedDuration = 1500;
    rec.actualDuration = 1500;
    rec.finishType = yanlv::FinishType::Normal;
    int64_t recId = repo.AddRecord(rec);
    TEST_ASSERT(recId > 0, "Failed to insert record under catId");

    // 删除自定义分类
    bool deleted = repo.DeleteCategory(catId);
    TEST_ASSERT(deleted, "Failed to delete custom category");

    // 校验记录分类是否已自动变更为 1 ("未分类")，数据 100% 保留
    auto records = repo.GetRecords();
    TEST_ASSERT(!records.empty(), "Records should not be lost after category deletion");
    TEST_ASSERT(records[0].categoryId == 1, "Deleted category record must be migrated to category id=1");

    // 校验 GetAllCategories 不再包含 catId
    cats = repo.GetAllCategories();
    for (const auto& c : cats) {
        TEST_ASSERT(c.id != catId, "Deleted category still exists in GetAllCategories");
    }

    repo.Close();
    if (fs::exists("test_yanlv.db")) fs::remove("test_yanlv.db");
    std::cout << "[PASS] Database and Category Management passed!" << std::endl;
    return true;
}

bool TestRecordsAndStatistics() {
    std::cout << "[RUN] Testing Records CRUD and Statistics Sync..." << std::endl;
    std::wstring testDb = L"test_stats.db";
    if (fs::exists("test_stats.db")) fs::remove("test_stats.db");

    auto& repo = yanlv::Repository::Instance();
    repo.Initialize(testDb);

    int64_t catAlgo = repo.AddCategory(L"数据结构与算法");

    // 添加记录 1: 算法课 25 分钟 (正常完成)
    yanlv::StudyRecord rec1;
    rec1.categoryId = catAlgo;
    rec1.startTime = 1700000000;
    rec1.endTime = 1700001500;
    rec1.plannedDuration = 1500;
    rec1.actualDuration = 1500;
    rec1.finishType = yanlv::FinishType::Normal;
    int64_t r1 = repo.AddRecord(rec1);
    TEST_ASSERT(r1 > 0, "Record 1 insert failed");

    // 添加记录 2: 未分类 10 分钟 (提前结束)
    yanlv::StudyRecord rec2;
    rec2.categoryId = 1;
    rec2.startTime = 1700002000;
    rec2.endTime = 1700002600;
    rec2.plannedDuration = 1500;
    rec2.actualDuration = 600;
    rec2.finishType = yanlv::FinishType::Aborted;
    int64_t r2 = repo.AddRecord(rec2);
    TEST_ASSERT(r2 > 0, "Record 2 insert failed");

    // 校验总体统计
    auto overall = repo.GetOverallStatistics();
    TEST_ASSERT(overall.totalCount == 2, "Total count should be 2");
    TEST_ASSERT(overall.totalDurationSeconds == 2100, "Total duration should be 2100s");

    // 校验类别统计
    auto catStats = repo.GetCategoryStatistics();
    TEST_ASSERT(catStats.size() >= 2, "Category stats should have at least 2 items");

    // 测试修改记录分类: 把记录2从“未分类”转移到“数据结构与算法”
    bool catUpdated = repo.UpdateRecordCategory(r2, catAlgo);
    TEST_ASSERT(catUpdated, "Failed to update record category");

    // 转移后总体统计不变，分类统计转移
    overall = repo.GetOverallStatistics();
    TEST_ASSERT(overall.totalCount == 2, "Overall total count should remain 2");
    TEST_ASSERT(overall.totalDurationSeconds == 2100, "Overall duration should remain 2100s");

    catStats = repo.GetCategoryStatistics();
    for (const auto& item : catStats) {
        if (item.categoryId == catAlgo) {
            TEST_ASSERT(item.totalCount == 2, "CatAlgo count should now be 2");
            TEST_ASSERT(item.totalDurationSeconds == 2100, "CatAlgo duration should now be 2100s");
        } else if (item.categoryId == 1) {
            TEST_ASSERT(item.totalCount == 0, "Default cat count should now be 0");
            TEST_ASSERT(item.totalDurationSeconds == 0, "Default cat duration should now be 0");
        }
    }

    // 测试删除无效记录: 删除记录2
    bool deleted = repo.DeleteRecord(r2);
    TEST_ASSERT(deleted, "Failed to delete record");
    TEST_ASSERT(!repo.DeleteRecord(r2), "Deleting non-existent record should return false");
    TEST_ASSERT(!repo.UpdateRecordCategory(999999, catAlgo), "Updating non-existent record should return false");

    // 测试按类别筛选记录
    auto filteredAlgo = repo.GetRecords(catAlgo);
    TEST_ASSERT(filteredAlgo.size() == 1, "Filtered algo records should have 1 item");
    TEST_ASSERT(filteredAlgo[0].id == r1, "Filtered record ID mismatch");

    auto filteredEmpty = repo.GetRecords(999999);
    TEST_ASSERT(filteredEmpty.empty(), "Filtered non-existent category should be empty");

    overall = repo.GetOverallStatistics();
    TEST_ASSERT(overall.totalCount == 1, "Overall count should decrease to 1 after deletion");
    TEST_ASSERT(overall.totalDurationSeconds == 1500, "Overall duration should decrease to 1500s");

    repo.Close();
    if (fs::exists("test_stats.db")) fs::remove("test_stats.db");
    std::cout << "[PASS] Records CRUD and Statistics Sync passed!" << std::endl;
    return true;
}

bool TestHeartbeatAndCrashRecovery() {
    std::cout << "[RUN] Testing 15s Heartbeat and Crash Recovery..." << std::endl;
    std::wstring testDb = L"test_recovery.db";
    if (fs::exists("test_recovery.db")) fs::remove("test_recovery.db");

    auto& repo = yanlv::Repository::Instance();
    repo.Initialize(testDb);

    // 模拟一次进行中的学习因断电或崩溃未正常结束
    yanlv::ActiveSession session;
    session.categoryId = 1;
    session.startTime = 1700000000;
    session.plannedDuration = 1500;
    session.elapsedSeconds = 480; // 已学 8 分钟
    session.isPaused = false;
    repo.SaveActiveSession(session);

    // 模拟软件重启，触发容灾恢复
    yanlv::StudyRecord recovered;
    bool hadInterrupted = repo.CheckAndRecoverInterruptedSession(&recovered);
    TEST_ASSERT(hadInterrupted, "Should detect and recover interrupted session");
    TEST_ASSERT(recovered.actualDuration == 480, "Recovered duration mismatch");
    TEST_ASSERT(recovered.finishType == yanlv::FinishType::Interrupted, "Should mark as Interrupted");

    // 再次检查应已被消费，不能重复恢复
    bool doubleCheck = repo.CheckAndRecoverInterruptedSession(nullptr);
    TEST_ASSERT(!doubleCheck, "Session should not be recovered twice");

    repo.Close();
    if (fs::exists("test_recovery.db")) fs::remove("test_recovery.db");
    std::cout << "[PASS] 15s Heartbeat and Crash Recovery passed!" << std::endl;
    return true;
}

bool TestTimerEngineLifecycle() {
    std::cout << "[RUN] Testing TimerEngine Lifecycle & State Transitions..." << std::endl;
    std::wstring testDb = L"test_engine.db";
    if (fs::exists("test_engine.db")) fs::remove("test_engine.db");

    auto& repo = yanlv::Repository::Instance();
    repo.Initialize(testDb);

    auto& engine = yanlv::TimerEngine::Instance();
    engine.Initialize();

    // 注册状态回调，验证回调重入 GetRemainingSeconds() 绝不死锁
    engine.SetOnStateChange([&](yanlv::TimerState oldSt, yanlv::TimerState newSt) {
        (void)oldSt;
        (void)newSt;
        int64_t rem = engine.GetRemainingSeconds();
        (void)rem;
    });

    TEST_ASSERT(engine.GetState() == yanlv::TimerState::Idle, "Initial state should be Idle");

    // 开启 10 秒倒计时
    bool started = engine.StartStudy(1, 10);
    TEST_ASSERT(started, "Failed to start study");
    TEST_ASSERT(engine.GetState() == yanlv::TimerState::Studying, "State should be Studying");
    TEST_ASSERT(engine.GetDefaultDuration() == 10, "Default duration should sync with last study duration");

    // 测试暂停
    bool paused = engine.Pause();
    TEST_ASSERT(paused, "Failed to pause");
    TEST_ASSERT(engine.GetState() == yanlv::TimerState::Paused, "State should be Paused");

    // 测试继续
    bool resumed = engine.Resume();
    TEST_ASSERT(resumed, "Failed to resume");
    TEST_ASSERT(engine.GetState() == yanlv::TimerState::Studying, "State should be Studying");

    // 测试提前结束
    bool aborted = engine.Abort();
    TEST_ASSERT(aborted, "Failed to abort");
    TEST_ASSERT(engine.GetState() == yanlv::TimerState::Idle, "State should return to Idle");

    // 验证提前结束有如实生成记录
    auto records = repo.GetRecords();
    TEST_ASSERT(records.size() == 1, "Aborted study should produce 1 record");
    TEST_ASSERT(records[0].finishType == yanlv::FinishType::Aborted, "Record finish type should be Aborted");

    // 测试取消学习（不应生成新记录，且保留默认时长）
    TEST_ASSERT(engine.StartStudy(1, 1800), "Failed to start study for cancel test");
    TEST_ASSERT(engine.CancelStudy(), "Failed to cancel study");
    TEST_ASSERT(engine.GetState() == yanlv::TimerState::Idle, "State after cancel should be Idle");
    TEST_ASSERT(engine.GetDefaultDuration() == 1800, "Default duration should stay 1800 after cancel");
    records = repo.GetRecords();
    TEST_ASSERT(records.size() == 1, "Canceled study must not produce a record");

    repo.Close();
    if (fs::exists("test_engine.db")) fs::remove("test_engine.db");
    std::cout << "[PASS] TimerEngine Lifecycle & State Transitions passed!" << std::endl;
    return true;
}

bool TestConfigPersistenceAndClockPosition() {
    std::cout << "[RUN] Testing Config Persistence and Independent Clock Position Saving..." << std::endl;
    std::wstring testDb = L"test_config.db";
    if (fs::exists("test_config.db")) fs::remove("test_config.db");

    auto& repo = yanlv::Repository::Instance();
    TEST_ASSERT(repo.Initialize(testDb), "Failed to initialize test DB for config");

    yanlv::AppConfig c1;
    c1.breakMode = yanlv::BreakMode::Auto;
    c1.lastDurationSeconds = 1800;
    c1.lastCategoryId = 2;
    c1.breakDurationSeconds = 600;
    c1.autoLoopPomodoro = true;
    c1.multiMonitorBreak = false;
    c1.syncFolderPath = L"/tmp/yanlv_sync_dir";
    c1.hotkeyToggleClock = "Ctrl+Shift+Y";
    c1.hotkeyTogglePause = "Ctrl+Shift+P";
    c1.customMediaPath = L"C:\\test\\video.mp4";
    c1.videoMuted = false;
    c1.clockPosX = 250;
    c1.clockPosY = 350;
    c1.alwaysOnTop = false;
    c1.clockOpacityPercent = 45;
    c1.clockFontSize = 32;
    c1.clockTextColor = "#2563EB";
    c1.showRealTimeWhenIdle = false;

    TEST_ASSERT(repo.SaveConfig(c1), "SaveConfig failed");

    yanlv::AppConfig cLoaded;
    TEST_ASSERT(repo.LoadConfig(cLoaded), "LoadConfig failed");
    TEST_ASSERT(cLoaded.breakMode == yanlv::BreakMode::Auto, "breakMode mismatch");
    TEST_ASSERT(cLoaded.lastDurationSeconds == 1800, "lastDurationSeconds mismatch");
    TEST_ASSERT(cLoaded.lastCategoryId == 2, "lastCategoryId mismatch");
    TEST_ASSERT(cLoaded.breakDurationSeconds == 600, "breakDurationSeconds mismatch");
    TEST_ASSERT(cLoaded.autoLoopPomodoro == true, "autoLoopPomodoro mismatch");
    TEST_ASSERT(cLoaded.multiMonitorBreak == false, "multiMonitorBreak mismatch");
    TEST_ASSERT(cLoaded.syncFolderPath == L"/tmp/yanlv_sync_dir", "syncFolderPath mismatch");
    TEST_ASSERT(cLoaded.hotkeyToggleClock == "Ctrl+Shift+Y", "hotkeyToggleClock mismatch");
    TEST_ASSERT(cLoaded.hotkeyTogglePause == "Ctrl+Shift+P", "hotkeyTogglePause mismatch");
    TEST_ASSERT(cLoaded.customMediaPath == L"C:\\test\\video.mp4", "customMediaPath mismatch");
    TEST_ASSERT(cLoaded.videoMuted == false, "videoMuted mismatch");
    TEST_ASSERT(cLoaded.clockPosX == 250, "clockPosX mismatch");
    TEST_ASSERT(cLoaded.clockPosY == 350, "clockPosY mismatch");
    TEST_ASSERT(cLoaded.alwaysOnTop == false, "alwaysOnTop mismatch");
    TEST_ASSERT(cLoaded.clockOpacityPercent == 45, "clockOpacityPercent mismatch");
    TEST_ASSERT(cLoaded.clockFontSize == 32, "clockFontSize mismatch");
    TEST_ASSERT(cLoaded.clockTextColor == "#2563EB", "clockTextColor mismatch");
    TEST_ASSERT(cLoaded.showRealTimeWhenIdle == false, "showRealTimeWhenIdle mismatch");

    // 测试仅更新坐标与置顶，确保其他所有设置完全不受影响
    TEST_ASSERT(repo.SaveClockPosition(600, 700, true), "SaveClockPosition failed");

    yanlv::AppConfig cAfterPos;
    TEST_ASSERT(repo.LoadConfig(cAfterPos), "LoadConfig after SaveClockPosition failed");
    TEST_ASSERT(cAfterPos.clockPosX == 600, "Updated clockPosX mismatch");
    TEST_ASSERT(cAfterPos.clockPosY == 700, "Updated clockPosY mismatch");
    TEST_ASSERT(cAfterPos.alwaysOnTop == true, "Updated alwaysOnTop mismatch");
    // 关键断言：其他个性化设置绝不被覆盖或倒退
    TEST_ASSERT(cAfterPos.breakMode == yanlv::BreakMode::Auto, "breakMode should remain Auto");
    TEST_ASSERT(cAfterPos.customMediaPath == L"C:\\test\\video.mp4", "customMediaPath should remain unchanged");
    TEST_ASSERT(cAfterPos.videoMuted == false, "videoMuted should remain false");
    TEST_ASSERT(cAfterPos.clockOpacityPercent == 45, "clockOpacityPercent should remain 45");
    TEST_ASSERT(cAfterPos.clockFontSize == 32, "clockFontSize should remain 32");
    TEST_ASSERT(cAfterPos.clockTextColor == "#2563EB", "clockTextColor should remain #2563EB");
    TEST_ASSERT(cAfterPos.showRealTimeWhenIdle == false, "showRealTimeWhenIdle should remain false");

    repo.Close();

    // 校验损坏或非法 settings 值不会导致 LoadConfig 崩溃
    sqlite3* rawDb = nullptr;
    TEST_ASSERT(sqlite3_open("test_config.db", &rawDb) == SQLITE_OK, "Failed to reopen raw test_config.db");
    TEST_ASSERT(sqlite3_exec(rawDb,
        "INSERT OR REPLACE INTO settings (key, value) VALUES "
        "('last_duration', 'not_a_number'), ('clock_opacity', '999'), ('clock_font_size', 'bad');",
        nullptr, nullptr, nullptr) == SQLITE_OK, "Failed to inject malformed settings");
    sqlite3_close(rawDb);

    TEST_ASSERT(repo.Initialize(testDb), "Failed to reinitialize repo after malformed settings");
    yanlv::AppConfig cResilient;
    TEST_ASSERT(repo.LoadConfig(cResilient), "LoadConfig should not crash on malformed settings");
    TEST_ASSERT(cResilient.lastDurationSeconds == 25 * 60, "Invalid duration should keep default");
    TEST_ASSERT(cResilient.clockOpacityPercent == 100, "Opacity should be clamped to 100");
    TEST_ASSERT(cResilient.clockFontSize == 22, "Invalid font size should keep default");

    repo.Close();
    if (fs::exists("test_config.db")) fs::remove("test_config.db");
    std::cout << "[PASS] Config Persistence and Independent Clock Position Saving passed!" << std::endl;
    return true;
}

bool TestUpdaterLogic() {
    std::cout << "[RUN] Testing Updater Version Comparison and JSON Parsing..." << std::endl;

    TEST_ASSERT(std::wstring(yanlv::Updater::GetCurrentVersion()) == L"v1.3.0", "Current version should match v1.3.0");

    // 1. 版本对比测试
    bool hasUpdate = false;
    TEST_ASSERT(yanlv::Updater::CompareVersions("v1.0.0", "v1.0.0", hasUpdate), "Compare same version failed");
    TEST_ASSERT(!hasUpdate, "Same version should have no update");

    TEST_ASSERT(yanlv::Updater::CompareVersions("v1.3.0", "v1.3.0", hasUpdate), "Compare v1.3.0 same version failed");
    TEST_ASSERT(!hasUpdate, "v1.3.0 vs v1.3.0 must not report update");

    TEST_ASSERT(yanlv::Updater::CompareVersions("v1.2.0", "v1.3.0", hasUpdate), "Compare v1.2.0 to v1.3.0 failed");
    TEST_ASSERT(hasUpdate, "v1.3.0 should trigger update from v1.2.0");

    TEST_ASSERT(yanlv::Updater::CompareVersions("v1.0.0", "v1.0.1", hasUpdate), "Compare patch version failed");
    TEST_ASSERT(hasUpdate, "v1.0.1 should trigger update from v1.0.0");

    TEST_ASSERT(yanlv::Updater::CompareVersions("v1.0.0", "v1.1.0", hasUpdate), "Compare minor version failed");
    TEST_ASSERT(hasUpdate, "v1.1.0 should trigger update from v1.0.0");

    TEST_ASSERT(yanlv::Updater::CompareVersions("v1.0.0", "v2.0.0", hasUpdate), "Compare major version failed");
    TEST_ASSERT(hasUpdate, "v2.0.0 should trigger update from v1.0.0");

    TEST_ASSERT(yanlv::Updater::CompareVersions("v1.2.0", "v1.1.9", hasUpdate), "Compare older version failed");
    TEST_ASSERT(!hasUpdate, "Older version should not trigger update");

    // 2. JSON 提取测试（含空格与转义斜杠）
    std::string sampleJson = 
        "{\"tag_name\" : \"v1.0.1\",\"name\":\"言律时钟 v1.0.1 发布\",\"html_url\":\"https:\\/\\/github.com\\/test\\/releases\\/tag\\/v1.0.1\",\"body\":\"Bug fixes\\nand improvements\"}";

    std::string tag = yanlv::Updater::ExtractJsonString(sampleJson, "tag_name");
    TEST_ASSERT(tag == "v1.0.1", "Extract tag_name mismatch");

    std::string name = yanlv::Updater::ExtractJsonString(sampleJson, "name");
    TEST_ASSERT(name == "言律时钟 v1.0.1 发布", "Extract name mismatch");

    std::string url = yanlv::Updater::ExtractJsonString(sampleJson, "html_url");
    TEST_ASSERT(url == "https://github.com/test/releases/tag/v1.0.1", "Extract html_url mismatch");

    std::string body = yanlv::Updater::ExtractJsonString(sampleJson, "body");
    TEST_ASSERT(body == "Bug fixes\nand improvements", "Extract body mismatch");

    // 3. 验证与 GitHub Releases API 的在线网络检测
    auto liveInfo = yanlv::Updater::CheckForUpdatesSync();
    if (liveInfo.errorMessage.empty()) {
        std::cout << "  -> [在线检测] GitHub 接口联通正常，最新版本: "
                  << yanlv::utils::WideToUtf8(liveInfo.latestVersion)
                  << ", 标题: " << yanlv::utils::WideToUtf8(liveInfo.releaseTitle) << std::endl;
        TEST_ASSERT(!liveInfo.latestVersion.empty(), "Latest version string should not be empty");
    } else {
        std::cout << "  -> [提示] " << yanlv::utils::WideToUtf8(liveInfo.errorMessage) << std::endl;
    }

    std::cout << "[PASS] Updater Version Comparison and JSON Parsing passed!" << std::endl;
    return true;
}

bool TestPlatformUtils() {
    std::cout << "[RUN] Testing Cross-Platform UTF-8 & Color Utilities..." << std::endl;
    std::wstring orig = L"言律时钟 - 算法刷题 ⏱";
    std::string utf8 = yanlv::utils::WideToUtf8(orig);
    std::wstring back = yanlv::utils::Utf8ToWide(utf8);
    TEST_ASSERT(back == orig, "UTF-8 <-> Wide roundtrip mismatch");

    unsigned int r = 0, g = 0, b = 0;
    yanlv::utils::ParseHexRgb("#39C5BB", r, g, b);
    TEST_ASSERT(r == 0x39 && g == 0xC5 && b == 0xBB, "ParseHexRgb mismatch");

    yanlv::utils::ParseHexRgb("invalid", r, g, b);
    TEST_ASSERT(r == 15 && g == 23 && b == 42, "ParseHexRgb fallback mismatch");

    std::cout << "[PASS] Cross-Platform UTF-8 & Color Utilities passed!" << std::endl;
    return true;
}

bool TestDailyStatsAndCrossMachineSync() {
    std::cout << "[RUN] Testing Daily Statistics and JSON/DB Export & Merge Sync..." << std::endl;
    for (const char* f : {"test_sync_src.db", "test_sync_dst.db", "test_sync_export.json"}) {
        if (fs::exists(f)) fs::remove(f);
    }

    auto& repo = yanlv::Repository::Instance();
    TEST_ASSERT(repo.Initialize(L"test_sync_src.db"), "Failed to init src db");

    int64_t catCpp = repo.AddCategory(L"C++ 工程");
    TEST_ASSERT(catCpp > 1, "Failed to add C++ category");

    int64_t nowTs = static_cast<int64_t>(std::time(nullptr));
    yanlv::StudyRecord r1;
    r1.categoryId = catCpp;
    r1.startTime = nowTs - 1500;
    r1.endTime = nowTs;
    r1.plannedDuration = 1500;
    r1.actualDuration = 1500;
    r1.finishType = yanlv::FinishType::Normal;
    TEST_ASSERT(repo.AddRecord(r1) > 0, "Failed to add today record");

    yanlv::StudyRecord r2;
    r2.categoryId = 1;
    r2.startTime = nowTs - 86400 - 600; // 昨天
    r2.endTime = nowTs - 86400;
    r2.plannedDuration = 1500;
    r2.actualDuration = 600;
    r2.finishType = yanlv::FinishType::Aborted;
    TEST_ASSERT(repo.AddRecord(r2) > 0, "Failed to add yesterday record");

    auto daily = repo.GetDailyStatistics(7);
    TEST_ASSERT(daily.size() == 7, "Daily stats should return 7 days");
    TEST_ASSERT(daily[6].totalDurationSeconds == 1500 && daily[6].totalCount == 1, "Today daily stats mismatch");
    TEST_ASSERT(daily[5].totalDurationSeconds == 600 && daily[5].totalCount == 1, "Yesterday daily stats mismatch");

    TEST_ASSERT(repo.ExportRecordsToJson(L"test_sync_export.json"), "ExportRecordsToJson failed");
    repo.Close();

    // 目标数据库先初始化并导入 JSON
    TEST_ASSERT(repo.Initialize(L"test_sync_dst.db"), "Failed to init dst db");
    yanlv::SyncSummary sumJson;
    TEST_ASSERT(repo.ImportAndMergeFromFile(L"test_sync_export.json", sumJson), "Import JSON failed");
    TEST_ASSERT(sumJson.categoriesAdded == 1, "Should add 1 category from JSON");
    TEST_ASSERT(sumJson.recordsAdded == 2, "Should add 2 records from JSON");
    TEST_ASSERT(sumJson.recordsSkipped == 0, "Should skip 0 on fresh import");

    // 重复导入同一个 .db 文件，验证 100% 去重
    yanlv::SyncSummary sumDbDup;
    TEST_ASSERT(repo.ImportAndMergeFromFile(L"test_sync_src.db", sumDbDup), "Import SQLite DB failed");
    TEST_ASSERT(sumDbDup.categoriesAdded == 0, "Duplicate DB import should add 0 categories");
    TEST_ASSERT(sumDbDup.recordsAdded == 0, "Duplicate DB import should add 0 records");
    TEST_ASSERT(sumDbDup.recordsSkipped == 2, "Duplicate DB import should skip 2 records");

    repo.Close();
    for (const char* f : {"test_sync_src.db", "test_sync_dst.db", "test_sync_export.json"}) {
        if (fs::exists(f)) fs::remove(f);
    }
    std::cout << "[PASS] Daily Statistics and JSON/DB Export & Merge Sync passed!" << std::endl;
    return true;
}

bool TestHotkeysSmartPollingAndSyncFolder() {
    std::cout << "[RUN] Testing Hotkey Parser, Smart Tick Polling & Folder Auto-Sync..." << std::endl;

    yanlv::utils::HotkeySpec sp{};
    TEST_ASSERT(yanlv::utils::ParseHotkeySpec(" ctrl + shift + p ", sp), "Failed to parse Ctrl+Shift+P");
    TEST_ASSERT(yanlv::utils::FormatHotkeySpec(sp) == "Ctrl+Shift+P", "Formatted hotkey mismatch");

    TEST_ASSERT(yanlv::utils::ParseHotkeySpec("Win+Alt+9", sp), "Failed to parse Win+Alt+9");
    TEST_ASSERT(yanlv::utils::FormatHotkeySpec(sp) == "Alt+Super+9", "Formatted Win+Alt+9 mismatch");

    TEST_ASSERT(!yanlv::utils::ParseHotkeySpec("Y", sp), "Single key without modifier should be rejected");
    TEST_ASSERT(!yanlv::utils::ParseHotkeySpec("Ctrl+F12", sp), "Unsupported key should be rejected");

    TEST_ASSERT(yanlv::AppController::RecommendedTickIntervalMs(yanlv::TimerState::Studying, false) == 150,
                "Studying interval should be 150ms");
    TEST_ASSERT(yanlv::AppController::RecommendedTickIntervalMs(yanlv::TimerState::Idle, true) == 500,
                "Idle realtime interval should be 500ms");
    TEST_ASSERT(yanlv::AppController::RecommendedTickIntervalMs(yanlv::TimerState::Idle, false) == 1000,
                "Idle static countdown interval should back off to 1000ms");

    std::error_code ec;
    fs::path syncDir = fs::path("test_sync_folder_dir");
    if (fs::exists(syncDir, ec)) fs::remove_all(syncDir, ec);
    fs::create_directories(syncDir, ec);
    for (const char* f : {"test_sync_folder_a.db", "test_sync_folder_b.db"}) {
        if (fs::exists(f, ec)) fs::remove(f, ec);
    }

    auto& repo = yanlv::Repository::Instance();
    TEST_ASSERT(repo.Initialize(L"test_sync_folder_a.db"), "Init sync A failed");
    int64_t catA = repo.AddCategory(L"Linux科研");
    TEST_ASSERT(catA > 1, "Add category A failed");
    int64_t nowTs = static_cast<int64_t>(std::time(nullptr));
    yanlv::StudyRecord ra{0, catA, L"", nowTs - 1200, nowTs, 1200, 1200, yanlv::FinishType::Normal};
    TEST_ASSERT(repo.AddRecord(ra) > 0, "Add record A failed");
    std::wstring remoteFileW = yanlv::utils::Utf8ToWide((syncDir / "yanlv_sync_peer_machine.json").string());
    TEST_ASSERT(repo.ExportRecordsToJson(remoteFileW), "Export peer snapshot failed");
    repo.Close();

    TEST_ASSERT(repo.Initialize(L"test_sync_folder_b.db"), "Init sync B failed");
    yanlv::SyncSummary sumB1;
    std::wstring syncDirW = yanlv::utils::Utf8ToWide(syncDir.string());
    TEST_ASSERT(repo.SyncWithFolder(syncDirW, sumB1), "SyncWithFolder failed");
    TEST_ASSERT(sumB1.categoriesAdded == 1 && sumB1.recordsAdded == 1 && sumB1.recordsSkipped == 0,
                "First SyncWithFolder summary mismatch");

    // 再次同步应完全去重，且目录中已生成本机快照
    yanlv::SyncSummary sumB2;
    TEST_ASSERT(repo.SyncWithFolder(syncDirW, sumB2), "Second SyncWithFolder failed");
    TEST_ASSERT(sumB2.categoriesAdded == 0 && sumB2.recordsAdded == 0 && sumB2.recordsSkipped == 2,
                "Second SyncWithFolder deduplication mismatch");
    repo.Close();

    fs::remove_all(syncDir, ec);
    for (const char* f : {"test_sync_folder_a.db", "test_sync_folder_b.db"}) {
        if (fs::exists(f, ec)) fs::remove(f, ec);
    }

    std::cout << "[PASS] Hotkey Parser, Smart Tick Polling & Folder Auto-Sync passed!" << std::endl;
    return true;
}

int main() {
    std::cout << "========================================" << std::endl;
    std::cout << "   言律时钟 (Yanlv-timer) 本地核心测试   " << std::endl;
    std::cout << "========================================" << std::endl;

    if (!TestPlatformUtils()) return 1;
    if (!TestDatabaseAndCategories()) return 1;
    if (!TestRecordsAndStatistics()) return 1;
    if (!TestHeartbeatAndCrashRecovery()) return 1;
    if (!TestTimerEngineLifecycle()) return 1;
    if (!TestConfigPersistenceAndClockPosition()) return 1;
    if (!TestUpdaterLogic()) return 1;
    if (!TestDailyStatsAndCrossMachineSync()) return 1;
    if (!TestHotkeysSmartPollingAndSyncFolder()) return 1;

    std::cout << "========================================" << std::endl;
    std::cout << "   ALL TESTS PASSED SUCCESSFULLY! (9/9) " << std::endl;
    std::cout << "========================================" << std::endl;
    return 0;
}
