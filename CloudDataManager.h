#ifndef CLOUD_DATA_MANAGER_H
#define CLOUD_DATA_MANAGER_H

#include <Arduino.h>
#include <ArduinoJson.h>

// ========== 云端推送数据结构 ==========
struct CloudData {
    // 猫咪健康值（0-100）
    int cat_health = -1;           // -1表示无效（未收到）
    
    // 新风健康值（0-100）
    int fresh_health = -1;
    
    // 过去10天历史曲线
    int history_curve[10] = {-1};  // -1表示无效
    bool has_history = false;
    
    // 昨天数据
    struct {
        struct {
            int count = 0;
            int total = 0;         // 克
        } feed;
        
        struct {
            int count = 0;
            int total = 0;         // 毫升
        } water;
        
        struct {
            int count = 0;
            int total = 0;         // 克
        } toilet;
        
        struct {
            int count = 0;
            float value = 0.0f;    // 体重（千克）
        } weight;
    } yesterday;
    
    uint32_t last_update_time = 0;
};

class CloudDataManager {
public:
    static CloudDataManager& getInstance();
    
    // 接收云端JSON数据并更新
    void updateFromJSON(const char* jsonStr);
    
    // 获取云端数据
    CloudData getCloudData() const { return cloud_data; }
    
    // 检查某项数据是否有效
    bool hasCatHealth() const { return cloud_data.cat_health >= 0; }
    bool hasFreshHealth() const { return cloud_data.fresh_health >= 0; }
    bool hasHistoryCurve() const { return cloud_data.has_history; }
    bool hasYesterdayData() const;
    
    // 打印当前云端数据（调试用）
    void printCloudData();
    
private:
    CloudDataManager();
    CloudData cloud_data;
};

#endif // CLOUD_DATA_MANAGER_H