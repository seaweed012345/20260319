#include "MPU6050Manager.h"
#include "DailyDataManager.h"

MPU6050Manager::MPU6050Manager() 
    : mpu_cabin(nullptr), 
      mpu_board(nullptr),
      buffer_index(0),
      last_valid_heart_rate(0),
      last_valid_hrv(0),
      has_new_valid_data(false),
      last_detection_result(IN_COOLDOWN),
      last_sample_time(0),
      last_detection_time(0),
      last_successful_detection(0),
      report_state(FIRST_OF_DAY),
      normal_count(0),
      abnormal_count(0),
      total_reports(0),
      need_report_flag(false),
      first_hr_of_day(0),
      max_hr_of_day(0),
      min_hr_of_day(999)
{
    accel_magnitude_buffer.resize(MPU_BUFFER_SIZE, 0.0f);
}

MPU6050Manager::~MPU6050Manager() {
}

void MPU6050Manager::init(MPU6050* cabin_sensor, MPU6050* board_sensor) {
    mpu_cabin = cabin_sensor;
    mpu_board = board_sensor;
    buffer_index = 0;
    last_sample_time = millis();
    last_detection_time = millis();
    last_successful_detection = 0;
    
    // 初始化每日数据
    report_state = FIRST_OF_DAY;
    normal_count = 0;
    abnormal_count = 0;
    total_reports = 0;
    need_report_flag = false;
    first_hr_of_day = 0;
    max_hr_of_day = 0;
    min_hr_of_day = 999;
    
    for (int i = 0; i < MPU_BUFFER_SIZE; i++) {
        accel_magnitude_buffer[i] = 0.0f;
    }
    
    Serial.println("[MPU6050Manager] initialized");
}

void MPU6050Manager::sensorTask() {
    Serial.println("[MPU6050Manager] task started");
    
    while (true) {
        unsigned long current_time = millis();
        
        // ========== 检查午夜清零 ==========
        if (DailyDataManager::getInstance().checkAndResetMidnight()) {
            resetForNewDay();
        }
        
        // ========== 每10ms采样一次 ==========
        if (current_time - last_sample_time >= MPU_SAMPLE_INTERVAL_MS) {
            int16_t ax1, ay1, az1, gx1, gy1, gz1;
            int16_t ax2, ay2, az2, gx2, gy2, gz2;
            
            if (mpu_cabin) {
                mpu_cabin->getMotion6(&ax1, &ay1, &az1, &gx1, &gy1, &gz1);
            }
            if (mpu_board) {
                mpu_board->getMotion6(&ax2, &ay2, &az2, &gx2, &gy2, &gz2);
            }
            
            float mag1 = calculateAccelMagnitude(ax1, ay1, az1);
            float mag2 = calculateAccelMagnitude(ax2, ay2, az2);
            float avg_mag = (mag1 + mag2) / 2.0f;
            
            accel_magnitude_buffer[buffer_index] = avg_mag;
            buffer_index = (buffer_index + 1) % MPU_BUFFER_SIZE;
            
            last_sample_time = current_time;
        }
        
        // ========== 每20秒尝试进行一次检测 ==========
        if (current_time - last_detection_time >= DETECTION_INTERVAL_MS) {
            last_detection_time = current_time;
            
            // 检查是否在冷却时间内
            if (isInCooldown()) {
                last_detection_result = IN_COOLDOWN;
                Serial.printf("[MPU6050Manager] In cooldown, next detection at: %ld\n", 
                             last_successful_detection + COOLDOWN_AFTER_SUCCESS);
                delay(1);
                continue;
            }
            
            // 尝试检测
            int hr = 0;
            int hrv = 0;
            
            if (detectHeartRate(hr, hrv)) {
                // 检测成功
                if (isValidHeartRate(hr)) {
                    last_valid_heart_rate = hr;
                    last_valid_hrv = hrv;
                    last_successful_detection = current_time;
                    has_new_valid_data = true;
                    last_detection_result = DETECTION_SUCCESS;
                    
                    Serial.printf("[MPU6050Manager] ✅ Detection SUCCESS: HR=%d bpm, HRV=%d ms\n", 
                                 hr, hrv);
                    
                    // 记录到每日统计
                    bool is_normal = isNormalHeartRate(hr);
                    recordHeartRateToDaily(hr, true, is_normal);
                    
                } else {
                    last_detection_result = INVALID_DATA;
                    Serial.printf("[MPU6050Manager] ❌ Detection INVALID: HR out of range (%d)\n", hr);
                    recordHeartRateToDaily(hr, false, false);
                }
            } else {
                last_detection_result = DETECTION_FAILED;
                Serial.println("[MPU6050Manager] ❌ Detection FAILED");
                recordHeartRateToDaily(0, false, false);
            }
        }
        
        delay(1);
    }  // ← while(true) 的闭合
}      // ← sensorTask() 的闭合

// ========== 内部方法：记录心率到每日统计 ==========
void MPU6050Manager::recordHeartRateToDaily(int hr, bool is_valid, bool is_normal) {
    if (!is_valid) {
        abnormal_count++;
        DailyDataManager::getInstance().recordHeartRateDetection(0, false, false);
        return;
    }
    
    // 记录第一次
    if (first_hr_of_day == 0) {
        first_hr_of_day = hr;
        report_state = FIRST_OF_DAY;
        need_report_flag = true;  // ★ 第一次必须上报
        total_reports++;
        
        Serial.printf("[MPU6050Manager] 🫀 First HR of day: %d bpm\n", hr);
    }
    
    // 更新范围
    if (hr > max_hr_of_day) max_hr_of_day = hr;
    if (hr < min_hr_of_day) min_hr_of_day = hr;
    
    // 上报状态机
    if (is_normal) {
        // ✅ 正常范围
        if (report_state != FIRST_OF_DAY) {
            normal_count++;
            
            // 每4次正常上报一次
            if (normal_count >= NORMAL_REPORT_INTERVAL) {
                need_report_flag = true;
                total_reports++;
                normal_count = 0;  // 重置计数
                
                Serial.printf("[MPU6050Manager] 📊 Normal count reached 4, prepare to report\n");
            }
        } else {
            // 从FIRST_OF_DAY转入NORMAL_COUNTING
            report_state = NORMAL_COUNTING;
            normal_count = 1;
        }
        
        Serial.printf("[MPU6050Manager] Normal HR: %d bpm (count: %d/4)\n", 
                     hr, normal_count);
    } else {
        // ⚠️ 异常范围
        abnormal_count++;
        normal_count = 0;  // 重置正常计数
        report_state = ABNORMAL_DETECTED;
        need_report_flag = true;  // ★ 异常立即上报
        total_reports++;
        
        Serial.printf("[MPU6050Manager] ⚠️ ABNORMAL HR: %d bpm (报告立即上报)\n", hr);
    }
    
    // 更新到全局数据管理器
    DailyDataManager::getInstance().recordHeartRateDetection(hr, is_valid, is_normal);
}

void MPU6050Manager::reportHeartRateDone() {
    need_report_flag = false;
    Serial.println("[MPU6050Manager] Report flag cleared after upload");
}

void MPU6050Manager::resetForNewDay() {
    Serial.println("\n[MPU6050Manager] 📅 Resetting for new day...");
    
    report_state = FIRST_OF_DAY;
    normal_count = 0;
    abnormal_count = 0;
    total_reports = 0;
    need_report_flag = false;
    first_hr_of_day = 0;
    max_hr_of_day = 0;
    min_hr_of_day = 999;
    last_valid_heart_rate = 0;
    last_valid_hrv = 0;
    
    Serial.println("[MPU6050Manager] ✅ Daily reset complete\n");
}

float MPU6050Manager::calculateAccelMagnitude(int16_t ax, int16_t ay, int16_t az) {
    // 转换为g值（MPU6050默认为2g，1g=16384 LSB）
    float ax_g = ax / 16384.0f;
    float ay_g = ay / 16384.0f;
    float az_g = az / 16384.0f;
    
    // 移除重力加速度
    az_g -= 1.0f;
    
    // 计算向量幅度
    float magnitude = sqrt(ax_g*ax_g + ay_g*ay_g + az_g*az_g);
    
    return magnitude;
}

float MPU6050Manager::calculateMean(const std::vector<float>& signal) {
    if (signal.empty()) return 0.0f;
    
    float sum = 0.0f;
    for (size_t i = 0; i < signal.size(); i++) {
        sum += signal[i];
    }
    return sum / signal.size();
}

float MPU6050Manager::calculateStdDev(const std::vector<float>& signal) {
    if (signal.empty()) return 0.0f;
    
    float mean = calculateMean(signal);
    float var_sum = 0.0f;
    
    for (size_t i = 0; i < signal.size(); i++) {
        float diff = signal[i] - mean;
        var_sum += diff * diff;
    }
    
    return sqrt(var_sum / signal.size());
}

bool MPU6050Manager::detectHeartRate(int& out_hr, int& out_hrv) {
    if (accel_magnitude_buffer.empty() || buffer_index == 0) {
        Serial.println("[MPU6050Manager] Buffer empty, skip detection");
        return false;
    }
    
    // ========== 计算均值和标准差 ==========
    float mean_val = calculateMean(accel_magnitude_buffer);
    float std_dev = calculateStdDev(accel_magnitude_buffer);
    
    // ========== 检查信号强度 ==========
    if (std_dev < MIN_SIGNAL_STRENGTH) {
        Serial.printf("[MPU6050Manager] ❌ Signal too weak: stdDev=%.3f\n", std_dev);
        return false;
    }
    
    float threshold = std_dev * 0.5f;
    
    // ========== 峰值检测（不使用vector，直接计数） ==========
    int peak_count = 0;
    int last_peak_idx = -1;
    int first_peak_idx = -1;
    
    for (size_t i = 1; i < accel_magnitude_buffer.size() - 1; i++) {
        float val = accel_magnitude_buffer[i] - mean_val;
        float prev_val = accel_magnitude_buffer[i-1] - mean_val;
        float next_val = accel_magnitude_buffer[i+1] - mean_val;
        
        // 检查是否是局部最大值
        if (val > prev_val && val > next_val && val > threshold) {
            // 检查峰值间隔
            if (last_peak_idx < 0 || (int)i - last_peak_idx > MIN_PEAK_INTERVAL) {
                peak_count++;
                
                // 只保存第一个和最后一个峰值
                if (first_peak_idx < 0) {
                    first_peak_idx = i;
                }
                last_peak_idx = i;
            }
        }
    }
    
    Serial.printf("[MPU6050Manager] Peaks detected: %d\n", peak_count);
    
    // ========== 检查峰值数量范围 ==========
    if (peak_count < MIN_PEAKS_REQUIRED) {
        Serial.printf("[MPU6050Manager] ❌ Too few peaks: %d (need >= %d)\n", 
                     peak_count, MIN_PEAKS_REQUIRED);
        return false;
    }
    
    if (peak_count > MAX_PEAKS_ALLOWED) {
        Serial.printf("[MPU6050Manager] ❌ Too many peaks: %d (need <= %d)\n", 
                     peak_count, MAX_PEAKS_ALLOWED);
        return false;
    }
    
    // ========== 检查峰值间隔规律性（不使用vector） ==========
    if (peak_count >= 2 && first_peak_idx >= 0 && last_peak_idx > first_peak_idx) {
        float total_interval = last_peak_idx - first_peak_idx;
        float avg_interval = total_interval / (peak_count - 1);
        
        Serial.printf("[MPU6050Manager] Average peak interval: %.1f samples\n", avg_interval);
        
        // 简单的合理性检查
        if (avg_interval < 5.0f || avg_interval > 200.0f) {
            Serial.printf("[MPU6050Manager] ❌ Invalid interval: %.1f (too small or too large)\n", avg_interval);
            return false;
        }
    }
    
    // ========== 计算心率 ==========
    float avg_peak_distance = (float)accel_magnitude_buffer.size() / peak_count;
    float peak_interval_ms = avg_peak_distance * MPU_SAMPLE_INTERVAL_MS;
    
    Serial.printf("[MPU6050Manager] Peak interval: %.1f ms\n", peak_interval_ms);
    
    if (peak_interval_ms > 0) {
        int hr = (int)(60000.0f / peak_interval_ms);
        out_hr = constrain(hr, HR_DETECTION_MIN, HR_DETECTION_MAX);
        out_hrv = (int)(std_dev * 100.0f);
        if (out_hrv < 0) out_hrv = 0;
        if (out_hrv > 100) out_hrv = 100;
        
        Serial.printf("[MPU6050Manager] ✅ Detection result: HR=%d bpm, HRV=%d, peaks=%d\n", 
                     out_hr, out_hrv, peak_count);
        return true;
    }
    
    Serial.println("[MPU6050Manager] ❌ Failed to calculate heart rate");
    return false;
}

bool MPU6050Manager::isInCooldown() const {
    if (last_successful_detection == 0) {
        return false;
    }
    
    unsigned long elapsed = millis() - last_successful_detection;
    return elapsed < COOLDOWN_AFTER_SUCCESS;
}

bool MPU6050Manager::isValidHeartRate(int hr) const {
    return (hr >= HR_DETECTION_MIN && hr <= HR_DETECTION_MAX);
}

bool MPU6050Manager::isNormalHeartRate(int hr) const {
    return (hr >= HR_NORMAL_MIN && hr <= HR_NORMAL_MAX);
}

bool MPU6050Manager::isAbnormalHeartRate(int hr) const {
    return !isNormalHeartRate(hr) && isValidHeartRate(hr);
}