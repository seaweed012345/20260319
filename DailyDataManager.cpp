#include "DailyDataManager.h"
#include <SPIFFS.h>
#include <ArduinoJson.h>

// 单例实现
static DailyDataManager* g_instance = nullptr;

DailyDataManager& DailyDataManager::getInstance() {
    if (!g_instance) {
        g_instance = new DailyDataManager();
    }
    return *g_instance;
}

DailyDataManager::DailyDataManager() 
    : last_checked_date(0), new_day_flag(false) {
    memset(&today_stats, 0, sizeof(today_stats));
}

void DailyDataManager::init() {
    Serial.println("\n[DailyDataManager] ========== Initializing ==========");
    
    today_stats.date = getCurrentDate();
    last_checked_date = today_stats.date;
    new_day_flag = false;
    today_stats.last_reset_time = millis();
    
    // 初始化范围值
    today_stats.heart_rate.max_hr = 0;
    today_stats.heart_rate.min_hr = 999;
    
    loadStats();  // 尝试从SPIFFS加载今天的数据
    
    Serial.printf("[DailyDataManager] ✅ Initialized for date: %u\n", today_stats.date);
    printDailySummary();
}

uint32_t DailyDataManager::getCurrentDate() const {
    time_t now = time(nullptr);
    struct tm* timeinfo = localtime(&now);
    
    uint32_t date = (timeinfo->tm_year + 1900) * 10000 +
                    (timeinfo->tm_mon + 1) * 100 +
                    timeinfo->tm_mday;
    return date;
}

bool DailyDataManager::checkAndResetMidnight() {
    uint32_t current_date = getCurrentDate();
    
    // 检查是否跨越午夜
    if (current_date != last_checked_date) {
        time_t now = time(nullptr);
        struct tm* timeinfo = localtime(&now);
        
        Serial.printf("\n[DailyDataManager] 📅 ========== NEW DAY DETECTED ==========\n");
        Serial.printf("[DailyDataManager] Previous: %u, Current: %u\n", 
                     last_checked_date, current_date);
        Serial.printf("[DailyDataManager] Current time: %04d-%02d-%02d %02d:%02d:%02d\n",
                     timeinfo->tm_year + 1900,
                     timeinfo->tm_mon + 1,
                     timeinfo->tm_mday,
                     timeinfo->tm_hour,
                     timeinfo->tm_min,
                     timeinfo->tm_sec);
        
        // 保存昨天的数据
        saveStats();
        
        // 重置所有数据
        resetAllData();
        
        today_stats.date = current_date;
        today_stats.last_reset_time = millis();
        last_checked_date = current_date;
        new_day_flag = true;
        
        Serial.println("[DailyDataManager] ✅ All daily data cleared!");
        Serial.println("[DailyDataManager] ========== END NEW DAY ==========\n");
        
        return true;
    }
    
    new_day_flag = false;
    return false;
}

void DailyDataManager::resetAllData() {
    Serial.println("[DailyDataManager] 🔄 Resetting all daily data...");
    
    // ★ 重置心率数据
    today_stats.heart_rate.normal_count = 0;
    today_stats.heart_rate.abnormal_count = 0;
    today_stats.heart_rate.failed_count = 0;
    today_stats.heart_rate.total_reports = 0;
    today_stats.heart_rate.first_hr = 0;
    today_stats.heart_rate.max_hr = 0;
    today_stats.heart_rate.min_hr = 999;
    today_stats.heart_rate.first_detection_time = 0;
    
    // ★ 重置代谢数据
    today_stats.metabolism.feed_count = 0;
    today_stats.metabolism.feed_total = 0.0f;
    today_stats.metabolism.drink_count = 0;
    today_stats.metabolism.drink_total = 0.0f;
    today_stats.metabolism.toilet_count = 0;
    today_stats.metabolism.toilet_total = 0.0f;
    
    // ★ 重置SGP30基线学习标志
    today_stats.sgp30.eco2_baseline = 0;
    today_stats.sgp30.tvoc_baseline = 0;
    today_stats.sgp30.baseline_learned = false;
    
    Serial.println("[DailyDataManager] ✅ Reset complete!");
}

void DailyDataManager::manualReset() {
    Serial.println("\n[DailyDataManager] 🔧 Manual reset triggered!");
    saveStats();
    resetAllData();
    today_stats.date = getCurrentDate();
    today_stats.last_reset_time = millis();
    Serial.println("[DailyDataManager] ✅ Manual reset complete!\n");
}

// ========== 数据更新 ==========
void DailyDataManager::recordHeartRateDetection(int hr, bool is_valid, bool is_normal) {
    if (!is_valid) {
        today_stats.heart_rate.failed_count++;
        return;
    }
    
    // 记录第一次
    if (today_stats.heart_rate.first_hr == 0) {
        today_stats.heart_rate.first_hr = hr;
        today_stats.heart_rate.first_detection_time = millis();
        Serial.printf("[DailyDataManager] 🫀 First HR of day: %d bpm\n", hr);
    }
    
    // 更新范围
    if (hr > today_stats.heart_rate.max_hr) {
        today_stats.heart_rate.max_hr = hr;
    }
    if (hr < today_stats.heart_rate.min_hr) {
        today_stats.heart_rate.min_hr = hr;
    }
    
    // 计数
    if (is_normal) {
        today_stats.heart_rate.normal_count++;
    } else {
        today_stats.heart_rate.abnormal_count++;
    }
    
    today_stats.last_update = millis();
}

void DailyDataManager::updateHeartRate(int normal_cnt, int abnormal_cnt, 
                                       int failed_cnt, int reports, 
                                       int first_hr, int max_hr, int min_hr) {
    today_stats.heart_rate.normal_count = normal_cnt;
    today_stats.heart_rate.abnormal_count = abnormal_cnt;
    today_stats.heart_rate.failed_count = failed_cnt;
    today_stats.heart_rate.total_reports = reports;
    if (first_hr > 0) today_stats.heart_rate.first_hr = first_hr;
    if (max_hr > 0) today_stats.heart_rate.max_hr = max_hr;
    if (min_hr > 0 && min_hr < 999) today_stats.heart_rate.min_hr = min_hr;
    today_stats.last_update = millis();
}

void DailyDataManager::updateMetabolism(int feed_cnt, float feed_tot,
                                       int drink_cnt, float drink_tot,
                                       int toilet_cnt, float toilet_tot) {
    today_stats.metabolism.feed_count = feed_cnt;
    today_stats.metabolism.feed_total = feed_tot;
    today_stats.metabolism.drink_count = drink_cnt;
    today_stats.metabolism.drink_total = drink_tot;
    today_stats.metabolism.toilet_count = toilet_cnt;
    today_stats.metabolism.toilet_total = toilet_tot;
    today_stats.last_update = millis();
}

void DailyDataManager::updateSGP30Baseline(int eco2, int tvoc, bool learned) {
    today_stats.sgp30.eco2_baseline = eco2;
    today_stats.sgp30.tvoc_baseline = tvoc;
    today_stats.sgp30.baseline_learned = learned;
    today_stats.last_update = millis();
}

void DailyDataManager::resetSGP30Baseline() {
    Serial.println("[DailyDataManager] 🌫️ Resetting SGP30 baseline...");
    today_stats.sgp30.eco2_baseline = 0;
    today_stats.sgp30.tvoc_baseline = 0;
    today_stats.sgp30.baseline_learned = false;
}

// ========== SPIFFS持久化 ==========
void DailyDataManager::saveStats() {
    if (!SPIFFS.begin(true)) {
        Serial.println("[DailyDataManager] ⚠️ SPIFFS mount failed");
        return;
    }
    
    File file = SPIFFS.open("/daily_stats.json", "w");
    if (!file) {
        Serial.println("[DailyDataManager] ⚠️ Failed to create file");
        SPIFFS.end();
        return;
    }
    
    DynamicJsonDocument doc(1024);
    
    // 序列化数据
    doc["date"] = today_stats.date;
    doc["reset_time"] = today_stats.last_reset_time;
    
    doc["hr"]["normal"] = today_stats.heart_rate.normal_count;
    doc["hr"]["abnormal"] = today_stats.heart_rate.abnormal_count;
    doc["hr"]["failed"] = today_stats.heart_rate.failed_count;
    doc["hr"]["reports"] = today_stats.heart_rate.total_reports;
    doc["hr"]["first"] = today_stats.heart_rate.first_hr;
    doc["hr"]["max"] = today_stats.heart_rate.max_hr;
    doc["hr"]["min"] = today_stats.heart_rate.min_hr;
    
    doc["metab"]["feed_cnt"] = today_stats.metabolism.feed_count;
    doc["metab"]["feed_tot"] = today_stats.metabolism.feed_total;
    doc["metab"]["drink_cnt"] = today_stats.metabolism.drink_count;
    doc["metab"]["drink_tot"] = today_stats.metabolism.drink_total;
    doc["metab"]["toilet_cnt"] = today_stats.metabolism.toilet_count;
    doc["metab"]["toilet_tot"] = today_stats.metabolism.toilet_total;
    
    doc["sgp30"]["eco2"] = today_stats.sgp30.eco2_baseline;
    doc["sgp30"]["tvoc"] = today_stats.sgp30.tvoc_baseline;
    doc["sgp30"]["learned"] = today_stats.sgp30.baseline_learned;
    
    serializeJson(doc, file);
    file.close();
    SPIFFS.end();
    
    Serial.printf("[DailyDataManager] 💾 Stats saved for date: %u\n", today_stats.date);
}

void DailyDataManager::loadStats() {
    if (!SPIFFS.begin(true)) {
        Serial.println("[DailyDataManager] SPIFFS mount failed, using defaults");
        return;
    }
    
    if (!SPIFFS.exists("/daily_stats.json")) {
        SPIFFS.end();
        Serial.println("[DailyDataManager] 📝 No saved stats, starting fresh");
        return;
    }
    
    File file = SPIFFS.open("/daily_stats.json", "r");
    if (!file) {
        SPIFFS.end();
        return;
    }
    
    DynamicJsonDocument doc(1024);
    DeserializationError error = deserializeJson(doc, file);
    file.close();
    SPIFFS.end();
    
    if (error) {
        Serial.println("[DailyDataManager] ⚠️ JSON parse error");
        return;
    }
    
    uint32_t saved_date = doc["date"];
    uint32_t today = getCurrentDate();
    
    if (saved_date == today) {
        // 同一天，恢复数据
        today_stats.heart_rate.normal_count = doc["hr"]["normal"] | 0;
        today_stats.heart_rate.abnormal_count = doc["hr"]["abnormal"] | 0;
        today_stats.heart_rate.failed_count = doc["hr"]["failed"] | 0;
        today_stats.heart_rate.total_reports = doc["hr"]["reports"] | 0;
        today_stats.heart_rate.first_hr = doc["hr"]["first"] | 0;
        today_stats.heart_rate.max_hr = doc["hr"]["max"] | 0;
        today_stats.heart_rate.min_hr = doc["hr"]["min"] | 999;
        
        today_stats.metabolism.feed_count = doc["metab"]["feed_cnt"] | 0;
        today_stats.metabolism.feed_total = doc["metab"]["feed_tot"] | 0.0f;
        today_stats.metabolism.drink_count = doc["metab"]["drink_cnt"] | 0;
        today_stats.metabolism.drink_total = doc["metab"]["drink_tot"] | 0.0f;
        today_stats.metabolism.toilet_count = doc["metab"]["toilet_cnt"] | 0;
        today_stats.metabolism.toilet_total = doc["metab"]["toilet_tot"] | 0.0f;
        
        today_stats.sgp30.eco2_baseline = doc["sgp30"]["eco2"] | 0;
        today_stats.sgp30.tvoc_baseline = doc["sgp30"]["tvoc"] | 0;
        today_stats.sgp30.baseline_learned = doc["sgp30"]["learned"] | false;
        
        Serial.println("[DailyDataManager] 📂 Restored today's stats");
    } else {
        Serial.printf("[DailyDataManager] Different day (%u vs %u), will start fresh\n", 
                     saved_date, today);
    }
}

void DailyDataManager::printDailySummary() {
    Serial.println("\n========== DAILY DATA SUMMARY ==========");
    Serial.printf("Date: %u | Reset time: %u ms\n", today_stats.date, today_stats.last_reset_time);
    
    Serial.println("\n--- Heart Rate ---");
    Serial.printf("First: %d bpm | Min: %d | Max: %d\n", 
                 today_stats.heart_rate.first_hr,
                 today_stats.heart_rate.min_hr,
                 today_stats.heart_rate.max_hr);
    Serial.printf("Normal: %d | Abnormal: %d | Failed: %d\n",
                 today_stats.heart_rate.normal_count,
                 today_stats.heart_rate.abnormal_count,
                 today_stats.heart_rate.failed_count);
    Serial.printf("Total Reports: %d\n", today_stats.heart_rate.total_reports);
    
    Serial.println("\n--- Metabolism ---");
    Serial.printf("Feed: %d times, %.1f g | Drink: %d times, %.1f ml\n",
                 today_stats.metabolism.feed_count, today_stats.metabolism.feed_total,
                 today_stats.metabolism.drink_count, today_stats.metabolism.drink_total);
    Serial.printf("Toilet: %d times, %.1f g\n",
                 today_stats.metabolism.toilet_count, today_stats.metabolism.toilet_total);
    
    Serial.println("\n--- SGP30 ---");
    Serial.printf("eCO2: %d | TVOC: %d | Baseline learned: %s\n",
                 today_stats.sgp30.eco2_baseline,
                 today_stats.sgp30.tvoc_baseline,
                 today_stats.sgp30.baseline_learned ? "Yes" : "No");
    Serial.println("=======================================\n");
}