#ifndef MOTION_DETECT_H
#define MOTION_DETECT_H

#include <stdint.h>

typedef enum {
    MOTION_NORMAL = 0,
    MOTION_IMPACT,        // 强烈撞击
    MOTION_FALL_SUSPECT,  // 疑似跌倒
    MOTION_FALL_CONFIRMED,// 跌倒确认
    MOTION_TILT_ABNORMAL  // 长时间倾斜
} MotionEvent;

typedef struct {
    float ax, ay, az;   // 加速度
    float gx, gy, gz;   // 角速度
    uint64_t timestamp; // us / ms
} IMUFrame;

/* 初始化 */
void motion_detect_init(void);

/* 输入一帧 IMU 数据，返回检测结果 */
MotionEvent motion_detect_update(const IMUFrame *frame);

#endif
