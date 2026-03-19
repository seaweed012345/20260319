#ifndef MPU6050MANAGER_H
#define MPU6050MANAGER_H

#include <Arduino.h>
#include "I2Cdev.h"
#include "MPU6050.h"
#include <vector>
#include <cmath>

// ========== 配置参数 ==========
#define MPU_SAMPLE_RATE 100              // 100Hz采样率
#define MPU_SAMPLE_INTERVAL_MS 10        // 10ms采样间隔
#define MPU_BUFFER_SIZE 1000             // 10秒数据缓存（100Hz * 10s）

// ========== 心率范围定义 ==========
#define HR_DETECTION_MIN 50              // 检测范围最小值
#define HR_DETECTION_MAX 180             // 检测范围最大值
#define HR_NORMAL_MIN 100                // 正常范围下限
#define HR_NORMAL_MAX 120                // 正常范围上限
#define HR_ALERT_THRESHOLD 150           // 警告阈值

// ========== 检测策略参数 ==========
#define DETECTION_INTERVAL_MS 120000      // 2分钟检测间隔
#define COOLDOWN_AFTER_SUCCESS 7200000   // 2小时冷却时间
#define MAX_RETRY_TIMES 3                // 最多重试3次
#define NORMAL_REPORT_INTERVAL 4         // 正常范围每4次上报1次

// ========== 心率检测的严格条件 ==========
#define MIN_SIGNAL_STRENGTH 0.05f        // 最小信号强度（标准差）
#define MIN_PEAKS_REQUIRED 8             // 最少峰值数（10秒内）
#define MAX_PEAKS_ALLOWED 20             // 最多峰值数（避免噪声）
#define MIN_PEAK_INTERVAL 10             // 最小峰值间隔（样本数，100ms）
#define MAX_INTERVAL_VARIANCE 0.5f       // 最大间隔变异系数

// ========== 心率上报状态 ==========
enum HeartRateReportState {
    FIRST_OF_DAY,      // 当天第1次检测
    NORMAL_COUNTING,   // 累计正常中（1-3个）
    ABNORMAL_DETECTED  // 异常被检测到
};

// ========== 检测结果 ==========
enum DetectionResult {
    DETECTION_SUCCESS = 0,     // 检测成功
    DETECTION_FAILED = -1,     // 检测失败
    INVALID_DATA = -2,         // 数据无效
    IN_COOLDOWN = -3           // 冷却中
};

class MPU6050Manager {
public:
    MPU6050Manager();
    ~MPU6050Manager();

    // 初始化
    void init(MPU6050* cabin_sensor, MPU6050* board_sensor);
    
    // 后台任务
    void sensorTask();
    
    // ========== 获取最后一次检测的数据 ==========
    int getLastHeartRate() const { return last_valid_heart_rate; }
    int getLastHRV() const { return last_valid_hrv; }
    bool hasNewData() const { return has_new_valid_data; }
    
    // 清除新数据标志
    void clearNewDataFlag() { has_new_valid_data = false; }
    
    // 获取检测状态
    DetectionResult getLastDetectionResult() const { return last_detection_result; }
    
    // ========== 每日数据管理接口 ==========
    int getNormalCount() const { return normal_count; }
    int getAbnormalCount() const { return abnormal_count; }
    int getTotalReports() const { return total_reports; }
    HeartRateReportState getCurrentState() const { return report_state; }
    int getFirstHeartRateOfDay() const { return first_hr_of_day; }
    int getMaxHeartRateOfDay() const { return max_hr_of_day; }
    int getMinHeartRateOfDay() const { return min_hr_of_day; }
    
    // 查询是否需要上报
    bool shouldReportHeartRate() const { return need_report_flag; }
    
    // 上报完成后清除标志
    void reportHeartRateDone();
    
    // 每天凌晨清零（DailyDataManager会调用）
    void resetForNewDay();

private:
    MPU6050* mpu_cabin;
    MPU6050* mpu_board;
    
    // 数据缓存
    std::vector<float> accel_magnitude_buffer;
    int buffer_index;
    
    // 检测结果（只保存有效数据）
    volatile int last_valid_heart_rate;
    volatile int last_valid_hrv;
    volatile bool has_new_valid_data;
    volatile DetectionResult last_detection_result;
    
    // 时间戳
    unsigned long last_sample_time;
    unsigned long last_detection_time;
    unsigned long last_successful_detection;
    
    // ========== 新增：每日统计数据 ==========
    HeartRateReportState report_state;
    int normal_count;           // 正常累计数
    int abnormal_count;         // 异常累计数
    int total_reports;          // 当天总上报次数
    bool need_report_flag;      // 当前是否需要上报
    int first_hr_of_day;        // 当天第一次HR
    int max_hr_of_day;          // 当天最高HR
    int min_hr_of_day;          // 当天最低HR
    
    // ========== 算法函数 ==========
    
    // 计算加速度幅度
    float calculateAccelMagnitude(int16_t ax, int16_t ay, int16_t az);
    
    // 心率检测（方案A：加强验证）
    bool detectHeartRate(int& out_hr, int& out_hrv);
    
    // 统计函数
    float calculateMean(const std::vector<float>& signal);
    float calculateStdDev(const std::vector<float>& signal);
    
    // 检查冷却时间
    bool isInCooldown() const;
    
    // 验证心率数据有效性
    bool isValidHeartRate(int hr) const;
    bool isNormalHeartRate(int hr) const;
    bool isAbnormalHeartRate(int hr) const;
    
    // 内部记录心率结果到日统计
    void recordHeartRateToDaily(int hr, bool is_valid, bool is_normal);
};

#endif