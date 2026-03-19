#include "CloudDataManager.h"

static CloudDataManager* g_instance = nullptr;

CloudDataManager& CloudDataManager::getInstance() {
    if (!g_instance) {
        g_instance = new CloudDataManager();
    }
    return *g_instance;
}

CloudDataManager::CloudDataManager() {
    memset(&cloud_data, 0, sizeof(cloud_data));
    cloud_data.cat_health = -1;
    cloud_data.fresh_health = -1;
    for (int i = 0; i < 10; i++) {
        cloud_data.history_curve[i] = -1;
    }
}

void CloudDataManager::updateFromJSON(const char* jsonStr) {
    if (!jsonStr || strlen(jsonStr) == 0) {
        Serial.println("[CloudDataManager] Empty JSON string");
        return;
    }
    
    DynamicJsonDocument doc(1024);
    DeserializationError error = deserializeJson(doc, jsonStr);
    
    if (error) {
        Serial.printf("[CloudDataManager] ❌ JSON parse error: %s\n", error.c_str());
        return;
    }
    
    Serial.println("[CloudDataManager] 📥 Received cloud data:");
    
    // ★ 更新猫咪健康值（如果有）
    if (doc.containsKey("cat_health")) {
        cloud_data.cat_health = doc["cat_health"];
        Serial.printf("[CloudDataManager] 🐱 Cat Health: %d\n", cloud_data.cat_health);
    }
    
    // ★ 更新新风健康值（如果有）
    if (doc.containsKey("fresh_health")) {
        cloud_data.fresh_health = doc["fresh_health"];
        Serial.printf("[CloudDataManager] 💨 Fresh Health: %d\n", cloud_data.fresh_health);
    }
    
    // ★ 更新历史曲线（如果有）
    if (doc.containsKey("history_curve")) {
        JsonArray arr = doc["history_curve"].as<JsonArray>();
        if (arr.size() == 10) {
            for (int i = 0; i < 10; i++) {
                cloud_data.history_curve[i] = arr[i];
            }
            cloud_data.has_history = true;
            Serial.println("[CloudDataManager] 📈 History Curve updated");
        }
    }
    
    // ★ 更新昨天数据（如果有）
    if (doc.containsKey("yesterday")) {
        JsonObject yesterday = doc["yesterday"];
        
        if (yesterday.containsKey("feed")) {
            cloud_data.yesterday.feed.count = yesterday["feed"]["count"];
            cloud_data.yesterday.feed.total = yesterday["feed"]["total"];
            Serial.printf("[CloudDataManager] 🍽️  Feed: %d times, %dg\n",
                         cloud_data.yesterday.feed.count,
                         cloud_data.yesterday.feed.total);
        }
        
        if (yesterday.containsKey("water")) {
            cloud_data.yesterday.water.count = yesterday["water"]["count"];
            cloud_data.yesterday.water.total = yesterday["water"]["total"];
            Serial.printf("[CloudDataManager] 💧 Water: %d times, %dml\n",
                         cloud_data.yesterday.water.count,
                         cloud_data.yesterday.water.total);
        }
        
        if (yesterday.containsKey("toilet")) {
            cloud_data.yesterday.toilet.count = yesterday["toilet"]["count"];
            cloud_data.yesterday.toilet.total = yesterday["toilet"]["total"];
            Serial.printf("[CloudDataManager] 🚽 Toilet: %d times, %dg\n",
                         cloud_data.yesterday.toilet.count,
                         cloud_data.yesterday.toilet.total);
        }
        
        if (yesterday.containsKey("weight")) {
            cloud_data.yesterday.weight.count = yesterday["weight"]["count"];
            cloud_data.yesterday.weight.value = yesterday["weight"]["value"];
            Serial.printf("[CloudDataManager] ⚖️  Weight: %d times, %.2fkg\n",
                         cloud_data.yesterday.weight.count,
                         cloud_data.yesterday.weight.value);
        }
    }
    
    cloud_data.last_update_time = millis();
    Serial.println("[CloudDataManager] ✅ Cloud data update complete\n");
}

bool CloudDataManager::hasYesterdayData() const {
    return cloud_data.yesterday.feed.count > 0 ||
           cloud_data.yesterday.water.count > 0 ||
           cloud_data.yesterday.toilet.count > 0 ||
           cloud_data.yesterday.weight.count > 0;
}

void CloudDataManager::printCloudData() {
    Serial.println("\n========== CLOUD DATA SUMMARY ==========");
    Serial.printf("Last Update: %u ms ago\n", millis() - cloud_data.last_update_time);
    
    if (cloud_data.cat_health >= 0) {
        Serial.printf("🐱 Cat Health: %d/100\n", cloud_data.cat_health);
    } else {
        Serial.println("🐱 Cat Health: N/A");
    }
    
    if (cloud_data.fresh_health >= 0) {
        Serial.printf("💨 Fresh Health: %d/100\n", cloud_data.fresh_health);
    } else {
        Serial.println("💨 Fresh Health: N/A");
    }
    
    if (cloud_data.has_history) {
        Serial.print("📈 History (10 days): ");
        for (int i = 0; i < 10; i++) {
            Serial.printf("%d ", cloud_data.history_curve[i]);
        }
        Serial.println();
    }
    
    if (hasYesterdayData()) {
        Serial.println("📅 Yesterday Data:");
        Serial.printf("   🍽️  Feed: %d × %dg = %dg total\n",
                     cloud_data.yesterday.feed.count,
                     cloud_data.yesterday.feed.total / max(1, cloud_data.yesterday.feed.count),
                     cloud_data.yesterday.feed.total);
        Serial.printf("   💧 Water: %d × %dml = %dml total\n",
                     cloud_data.yesterday.water.count,
                     cloud_data.yesterday.water.total / max(1, cloud_data.yesterday.water.count),
                     cloud_data.yesterday.water.total);
        Serial.printf("   🚽 Toilet: %d times, %dg total\n",
                     cloud_data.yesterday.toilet.count,
                     cloud_data.yesterday.toilet.total);
        Serial.printf("   ⚖️  Weight: %.2fkg\n",
                     cloud_data.yesterday.weight.value);
    }
    Serial.println("========================================\n");
}