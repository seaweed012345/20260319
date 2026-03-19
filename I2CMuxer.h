#ifndef I2CMUXER_H
#define I2CMUXER_H

#include <Arduino.h>
#include <Wire.h>

#define TCA9548A_ADDR 0x70

// 各通道定义（如需调整请同时修改主程序、TouchDriver等调用）
#define MUX_CH_TOUCH    0   // FT6336 触摸
#define MUX_CH_MPU1     1   // MPU6050#1
#define MUX_CH_MPU2     2   // MPU6050#2
#define MUX_CH_SGP30    3   // SGP30
#define MUX_CH_RESERVED 4   // 预留/其它

class I2CMuxer {
public:
    // 选通对应TCA9548A通道
    static void selectChannel(uint8_t ch) {
        Wire.beginTransmission(TCA9548A_ADDR);
        Wire.write(1 << ch);
        Wire.endTransmission();
        delay(2);
    }
};

#endif