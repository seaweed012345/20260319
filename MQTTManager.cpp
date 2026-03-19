#include "MQTTManager.h"
#include "Config.h"
#include "PassportService.h"
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <WiFi.h>

// ========== 新增：主线程MQTT安全上报标志 ==========
extern volatile bool needPublishStatus;

// ========== 新增：主线程安全UI刷新标志 ==========
extern volatile bool needUpdateLevelLabels;
extern int levelLabelsEat, levelLabelsDrink, levelLabelsToilet, levelLabelsWeight;
extern volatile bool needUpdateCurve;
extern int curveEat[10], curveDrink[10], curveToilet[10], curveWeight[10];

extern PassportService passportService;
extern SystemState systemState;
extern SensorReadings sensorReadings;

MQTTManager::MQTTManager(PubSubClient& client) : _client(client) {}

void MQTTManager::init() {
    _deviceId = passportService.getDeviceId();
    _client.setServer("mqtt.byyds.cn", 1883); // 修改为您的MQTT服务器
    _client.setCallback([this](char* topic, byte* payload, unsigned int length) {
        this->callback(topic, payload, length);
    });

    Serial.println("[MQTT] Manager initialized");
}

bool MQTTManager::reconnect() {
    if (_client.connected()) {
        return true;
    }

    Serial.print("[MQTT] Attempting connection...");

    if (_client.connect(_deviceId.c_str(), passportService.getAuthToken().c_str(), "")) {
        Serial.println(" ✅ connected");
        String subscribeTopic = "cat-cabinet/" + _deviceId + "/command";
        _client.subscribe(subscribeTopic.c_str());
        Serial.printf("[MQTT] Subscribed to: %s\n", subscribeTopic.c_str());
        return true;
    } else {
        Serial.print(" ❌ failed, rc=");
        Serial.print(_client.state());
        Serial.println(" try again in 5 seconds");
        return false;
    }
}

void MQTTManager::callback(char* topic, byte* payload, unsigned int length) {
    Serial.print("[MQTT] Message arrived [");
    Serial.print(topic);
    Serial.print("] ");

    String message;
    for (int i = 0; i < length; i++) {
        message += (char)payload[i];
    }
    Serial.println(message);

    StaticJsonDocument<512> doc;
    DeserializationError error = deserializeJson(doc, message);

    if (error) {
        Serial.print("[MQTT] JSON parse failed: ");
        Serial.println(error.c_str());
        return;
    }

    JsonObject command = doc.as<JsonObject>();
    handleCommand(command);
}

bool MQTTManager::isConnected() {
    return _client.connected();
}

void MQTTManager::publishData() {
    if (!reconnect()) return;

    StaticJsonDocument<512> doc;
    doc["mac"] = _deviceId;
    doc["timestamp"] = (long)time(nullptr);

    doc["food_weight"] = sensorReadings.food.weight;
    doc["water_weight"] = sensorReadings.water.weight;
    doc["litter_weight"] = sensorReadings.litter.weight;
    doc["temperature"] = sensorReadings.environment.temperature;
    doc["humidity"] = sensorReadings.environment.humidity;
    doc["air_quality"] = sensorReadings.environment.airQuality;
    doc["pressure"] = sensorReadings.environment.pressure;

    doc["uptime"] = sensorReadings.system.uptime;
    doc["fan_runtime"] = sensorReadings.system.fanRuntime;
    doc["fan_health"] = sensorReadings.system.fanHealth;

    signJsonDoc(doc);

    String output;
    serializeJson(doc, output);

    String topic = "cat-cabinet/" + _deviceId + "/data";
    _client.publish(topic.c_str(), output.c_str());
    Serial.printf("[MQTT] Data published to: %s\n", topic.c_str());
}

void MQTTManager::publishStatus() {
    if (!reconnect()) return;

    StaticJsonDocument<256> doc;
    doc["mac"] = _deviceId;
    doc["timestamp"] = (long)time(nullptr);

    doc["fan_auto_mode"] = systemState.fanAutoMode;
    doc["fan_manual_on"] = systemState.fanManualOn;
    doc["fan_running"] = systemState.fanRunning;
    doc["ambient_light"] = systemState.ambientLight;
    doc["main_light"] = systemState.mainLight;
    doc["current_page"] = systemState.currentPage;

    signJsonDoc(doc);

    String output;
    serializeJson(doc, output);

    String topic = "cat-cabinet/" + _deviceId + "/status";
    _client.publish(topic.c_str(), output.c_str());
    Serial.printf("[MQTT] Status published to: %s\n", topic.c_str());
}

// ========== ★ 新增：心率数据上传 ==========
void MQTTManager::publishHeartRate(int hr, int hrv, const String& reason) {
    if (!reconnect()) {
        Serial.println("[MQTT] ❌ Not connected, cannot publish heart rate");
        return;
    }

    StaticJsonDocument<256> doc;
    doc["mac"] = _deviceId;
    doc["timestamp"] = (long)time(nullptr);
    
    // 心率数据
    doc["data"]["hr"] = hr;
    doc["data"]["hrv"] = hrv;
    doc["data"]["reason"] = reason;  // "normal", "high", "low"
    
    // 健康等级判断
    if (hr >= 100 && hr <= 120) {
        doc["data"]["health_level"] = "normal";
    } else if (hr < 100) {
        doc["data"]["health_level"] = "low";
    } else if (hr > 120 && hr <= 150) {
        doc["data"]["health_level"] = "slightly_high";
    } else {
        doc["data"]["health_level"] = "high";
    }
    
    signJsonDoc(doc);

    String output;
    serializeJson(doc, output);

    String topic = "cat-cabinet/" + _deviceId + "/heartrate";
    bool published = _client.publish(topic.c_str(), output.c_str());
    
    if (published) {
        Serial.printf("[MQTT] 📤 Heart rate published: HR=%d bpm, HRV=%d ms, reason=%s\n", hr, hrv, reason.c_str());
    } else {
        Serial.println("[MQTT] ❌ Heart rate publish failed");
    }
}

// ========== ★ 新增：心率异常警告 ==========
void MQTTManager::publishHeartRateAlert(int hr, int hrv, const String& alertType) {
    if (!reconnect()) {
        Serial.println("[MQTT] ❌ Not connected, cannot publish heart rate alert");
        return;
    }

    String eventId = generateEventId();
    
    StaticJsonDocument<256> doc;
    doc["mac"] = _deviceId;
    doc["timestamp"] = (long)time(nullptr);
    doc["event_type"] = "heart_rate_alert";
    doc["event_id"] = eventId;
    doc["alert_type"] = alertType;  // "high", "low"
    doc["data"]["hr"] = hr;
    doc["data"]["hrv"] = hrv;
    
    signJsonDoc(doc);

    String output;
    serializeJson(doc, output);

    String topic = "cat-cabinet/" + _deviceId + "/events/heartrate_alert";
    bool published = _client.publish(topic.c_str(), output.c_str());
    
    if (published) {
        Serial.printf("[MQTT] 🚨 Alert published: type=%s, HR=%d bpm\n", alertType.c_str(), hr);
    } else {
        saveEventForRetry("heart_rate_alert", output, eventId);
    }
}

// ========== ★ 新增：体重事件上传（改进版） ==========
void MQTTManager::publishWeightEvent(const String& eventType, float weight, float delta, time_t timestamp) {
    if (!reconnect()) {
        Serial.println("[MQTT] ❌ Not connected, cannot publish weight event");
        return;
    }

    String eventId = generateEventId();
    
    StaticJsonDocument<384> doc;
    doc["mac"] = _deviceId;
    doc["timestamp"] = timestamp;
    doc["event_type"] = eventType;  // "eating", "drinking", "toilet"
    doc["event_id"] = eventId;
    doc["data"]["weight"] = weight;
    doc["data"]["delta"] = delta;
    
    signJsonDoc(doc);

    String output;
    serializeJson(doc, output);

    String topic = "cat-cabinet/" + _deviceId + "/events/" + eventType;
    bool published = _client.publish(topic.c_str(), output.c_str());
    
    if (published) {
        Serial.printf("[MQTT] 📤 Weight event published: type=%s, weight=%.2f, delta=%.2f\n", 
                     eventType.c_str(), weight, delta);
    } else {
        saveEventForRetry(eventType, output, eventId);
        Serial.printf("[MQTT] ⚠️ Weight event cached for retry: type=%s\n", eventType.c_str());
    }
}

// 发布带唯一ID的事件
void MQTTManager::publishEventWithId(const String& eventType, const String& data, const String& eventId) {
    if (!reconnect()) {
        saveEventForRetry(eventType, data, eventId);
        return;
    }

    StaticJsonDocument<512> doc;
    doc["mac"] = _deviceId;
    doc["timestamp"] = (long)time(nullptr);
    doc["event_type"] = eventType;
    doc["event_id"] = eventId;

    // data为JSON字符串，合并进doc["data"]
    StaticJsonDocument<384> dataDoc;
    deserializeJson(dataDoc, data);
    doc["data"] = dataDoc.as<JsonObject>();

    signJsonDoc(doc);

    String output;
    serializeJson(doc, output);

    String topic = "cat-cabinet/" + _deviceId + "/events/" + eventType;
    if (_client.publish(topic.c_str(), output.c_str())) {
        Serial.printf("[MQTT] 📤 Event published: type=%s, id=%s\n", eventType.c_str(), eventId.c_str());
    } else {
        saveEventForRetry(eventType, data, eventId);
        Serial.printf("[MQTT] ⚠️ Event cached for retry: type=%s\n", eventType.c_str());
    }
}

// 事件唯一ID（简单实现：mac+时间戳+随机数）
String MQTTManager::generateEventId() {
    char buf[48];
    snprintf(buf, sizeof(buf), "%s-%lu-%u", _deviceId.c_str(), (unsigned long)time(nullptr), (unsigned int)esp_random());
    return String(buf);
}

// 原publishEvent兼容旧接口
void MQTTManager::publishEvent(const String& eventType, const String& data) {
    String eventId = generateEventId();
    publishEventWithId(eventType, data, eventId);
}

// 事件本地缓存
bool MQTTManager::saveEventForRetry(const String& eventType, const String& data, const String& eventId) {
    int nextTail = (_eventCacheTail + 1) % EVENT_CACHE_SIZE;
    if (nextTail == _eventCacheHead) {
        _eventCacheHead = (_eventCacheHead + 1) % EVENT_CACHE_SIZE;
    }
    _eventCache[_eventCacheTail] = {eventType, data, eventId, millis(), false};
    _eventCacheTail = nextTail;
    Serial.printf("[MQTT] Event cached for retry: type=%s (total cached: %d)\n", 
                 eventType.c_str(), (_eventCacheTail - _eventCacheHead + EVENT_CACHE_SIZE) % EVENT_CACHE_SIZE);
    return true;
}

void MQTTManager::retryUnsentEvents() {
    if (!reconnect()) return;
    
    int pos = _eventCacheHead;
    int retryCount = 0;
    
    while (pos != _eventCacheTail) {
        if (!_eventCache[pos].sent) {
            publishEventWithId(_eventCache[pos].eventType, _eventCache[pos].data, _eventCache[pos].eventId);
            _eventCache[pos].sent = true;
            retryCount++;
        }
        pos = (pos + 1) % EVENT_CACHE_SIZE;
    }
    
    if (retryCount > 0) {
        Serial.printf("[MQTT] Retried %d unsent events\n", retryCount);
    }
}

void MQTTManager::loop() {
    _client.loop();
    retryUnsentEvents();
}

void MQTTManager::publishAck(const String& cmdId, bool success, const String& message) {
    if (!reconnect()) return;
    
    StaticJsonDocument<192> doc;
    doc["mac"] = _deviceId;
    doc["timestamp"] = (long)time(nullptr);
    doc["cmd_id"] = cmdId;
    doc["result"] = success ? "ok" : "fail";
    doc["msg"] = message;
    signJsonDoc(doc);

    String output;
    serializeJson(doc, output);
    String topic = "cat-cabinet/" + _deviceId + "/ack";
    _client.publish(topic.c_str(), output.c_str());
    Serial.printf("[MQTT] ACK published: cmd_id=%s, result=%s\n", cmdId.c_str(), success ? "ok" : "fail");
}

void MQTTManager::sendAck(const String& cmdId, bool success, const String& msg) {
    publishAck(cmdId, success, msg);
}

// 命令回调处理
void MQTTManager::handleCommand(const JsonObject& command) {
    Serial.println("[MQTT] Received command");
    String cmdId = command["cmd_id"] | "";
    String action = command["action"] | "";

    bool success = false;

    if (action == "set_main_light") {
        int value = command["value"] | 0;
        // 控制主灯...
        Serial.printf("[MQTT] Command: set_main_light=%d\n", value);
        success = true;
    } else if (action == "set_ambient_light") {
        int value = command["value"] | 0;
        // 控制氛围灯...
        Serial.printf("[MQTT] Command: set_ambient_light=%d\n", value);
        success = true;
    } else if (action == "set_fresh_auto") {
        int value = command["value"] | 0;
        // 控制新风自动...
        Serial.printf("[MQTT] Command: set_fresh_auto=%d\n", value);
        success = true;
    } else if (action == "set_fresh_manual") {
        int value = command["value"] | 0;
        // 控制新风手动...
        Serial.printf("[MQTT] Command: set_fresh_manual=%d\n", value);
        success = true;
    } else if (action == "set_yesterday_level") {
        levelLabelsEat    = command["eat"]    | 2;
        levelLabelsDrink  = command["drink"]  | 2;
        levelLabelsToilet = command["toilet"] | 2;
        levelLabelsWeight = command["weight"] | 2;
        needUpdateLevelLabels = true;
        Serial.printf("[MQTT] Command: set_yesterday_level eat=%d drink=%d toilet=%d weight=%d\n",
                     levelLabelsEat, levelLabelsDrink, levelLabelsToilet, levelLabelsWeight);
        success = true;
    } else if (action == "set_curve_history") {
        const JsonArray eatCurve = command["eat_curve"].as<JsonArray>();
        const JsonArray drinkCurve = command["drink_curve"].as<JsonArray>();
        const JsonArray toiletCurve = command["toilet_curve"].as<JsonArray>();
        const JsonArray weightCurve = command["weight_curve"].as<JsonArray>();
        for (int i = 0; i < 10; ++i) {
            curveEat[i] = eatCurve[i] | 0;
            curveDrink[i] = drinkCurve[i] | 0;
            curveToilet[i] = toiletCurve[i] | 0;
            curveWeight[i] = weightCurve[i] | 0;
        }
        needUpdateCurve = true;
        Serial.println("[MQTT] Command: set_curve_history");
        success = true;
    } else {
        Serial.printf("[MQTT] Command: unknown action '%s'\n", action.c_str());
        success = false;
    }

    sendAck(cmdId, success, success ? "success" : "unknown action");
    needPublishStatus = true;
}

void MQTTManager::publishCurveHistory(const JsonObject& history) {
    if (!reconnect()) return;
    
    StaticJsonDocument<1024> doc;
    doc["mac"] = _deviceId;
    doc["timestamp"] = (long)time(nullptr);
    doc["curve"] = history;
    signJsonDoc(doc);

    String output;
    serializeJson(doc, output);
    String topic = "cat-cabinet/" + _deviceId + "/curve";
    _client.publish(topic.c_str(), output.c_str());
    Serial.printf("[MQTT] Curve history published to: %s\n", topic.c_str());
}

void MQTTManager::publishDailyReport(const JsonObject& report) {
    if (!reconnect()) return;
    
    StaticJsonDocument<512> doc;
    doc["mac"] = _deviceId;
    doc["timestamp"] = (long)time(nullptr);
    doc["report"] = report;
    signJsonDoc(doc);

    String output;
    serializeJson(doc, output);
    String topic = "cat-cabinet/" + _deviceId + "/dailyreport";
    _client.publish(topic.c_str(), output.c_str());
    Serial.printf("[MQTT] Daily report published to: %s\n", topic.c_str());
}

void MQTTManager::publishDeviceInfo(const JsonObject& deviceInfo) {
    if (!reconnect()) return;
    
    StaticJsonDocument<384> doc;
    doc["mac"] = _deviceId;
    doc["timestamp"] = (long)time(nullptr);
    doc["device"] = deviceInfo;
    signJsonDoc(doc);

    String output;
    serializeJson(doc, output);
    String topic = "cat-cabinet/" + _deviceId + "/deviceinfo";
    _client.publish(topic.c_str(), output.c_str());
    Serial.printf("[MQTT] Device info published to: %s\n", topic.c_str());
}

void MQTTManager::signJsonDoc(JsonDocument& doc) {
    doc["sign"] = "demo_sign";
}