#ifndef DAILY_DATA_MANAGER_H
#define DAILY_DATA_MANAGER_H

#include <Arduino.h>
#include <time.h>

// ========== 每日统计数据结构 ==========
struct DailyStats {
    uint32_t date;                  // 日期(YYYYMMDD)
    uint32_t last_reset_time;       // 最后清零时间(毫秒)
    
    // 心率数据
    struct {
        int normal_count;           // 正常次数
        int abnormal_count;         // 异常次数
        int failed_count;           // 失败次数
        int total_reports;          // 总上报次数
        int first_hr;               // 当天第一次HR
        int max_hr;                 // 最高HR
        int min_hr;                 // 最低HR
        uint32_t first_detection_time;
    } heart_rate;
    
    // 代谢数据（来自EventDetector）
    struct {
        int feed_count;             // 进食次数
        float feed_total;           // 进食总量(g)
        int drink_count;            // 饮水次数
        float drink_total;          // 饮水总量(ml)
        int toilet_count;           // 排泄次数
        float toilet_total;         // 排泄总量(g)
    } metabolism;
    
    // SGP30空气质量
    struct {
        int eco2_baseline;          // eCO2基线
        int tvoc_baseline;          // TVOC基线
        bool baseline_learned;      // 基线是否已学习
    } sgp30;
    
    uint32_t last_update;
};

class DailyDataManager {
public:
    // 单例模式
    static DailyDataManager& getInstance();
    
    // ========== 初始化 ==========
    void init();
    
    // ========== 时间检查（主程序loop中每秒调用一次） ==========
    // 返回true表示刚跨越午夜，需要清零
    bool checkAndResetMidnight();
    
    // ========== 数据更新 ==========
    // 心率数据
    void updateHeartRate(int normal_cnt, int abnormal_cnt, int failed_cnt, 
                        int reports, int first_hr, int max_hr, int min_hr);
    void recordHeartRateDetection(int hr, bool is_valid, bool is_normal);
    
    // 代谢数据（来自EventDetector）
    void updateMetabolism(int feed_cnt, float feed_tot, 
                         int drink_cnt, float drink_tot,
                         int toilet_cnt, float toilet_tot);
    
    // SGP30数据
    void updateSGP30Baseline(int eco2, int tvoc, bool learned);
    void resetSGP30Baseline();
    
    // ========== 数据查询 ==========
    DailyStats getTodayStats() const { return today_stats; }
    uint32_t getCurrentDate() const;
    bool isNewDay() const { return new_day_flag; }
    void clearNewDayFlag() { new_day_flag = false; }
    
    // ========== 主动重置（备用） ==========
    void manualReset();
    
    // ========== 打印调试信息 ==========
    void printDailySummary();
    
private:
    DailyDataManager();
    
    DailyStats today_stats;
    uint32_t last_checked_date;
    bool new_day_flag;
    
    void resetAllData();
    void saveStats();      // 保存到SPIFFS
    void loadStats();      // 从SPIFFS加载
};

#endif // DAILY_DATA_MANAGER_H