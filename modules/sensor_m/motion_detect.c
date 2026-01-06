#include "motion_detect.h"
#include <math.h>

#define G              9.81f
#define IMPACT_TH      (2.8f * G)
#define FREEFALL_TH    (0.5f * G)
#define ROTATE_TH      300.0f
#define STILL_ROT_TH   20.0f

static uint64_t fall_start_ts = 0;
static int fall_state = 0;

void motion_detect_init(void)
{
    fall_start_ts = 0;
    fall_state = 0;
}

MotionEvent motion_detect_update(const IMUFrame *f)
{
    float acc_norm = sqrtf(f->ax*f->ax + f->ay*f->ay + f->az*f->az);
    float gyro_norm = sqrtf(f->gx*f->gx + f->gy*f->gy + f->gz*f->gz);

    /* 1. 强烈撞击 */
    if (acc_norm > IMPACT_TH) {
        return MOTION_IMPACT;
    }

    /* 2. 疑似跌倒：先失重或剧烈旋转 */
    if (!fall_state) {
        if (acc_norm < FREEFALL_TH || gyro_norm > ROTATE_TH) {
            fall_state = 1;
            fall_start_ts = f->timestamp;
            return MOTION_FALL_SUSPECT;
        }
    } else {
        /* 3. 跌倒确认：撞击 + 静止 */
        if (acc_norm > IMPACT_TH) {
            return MOTION_FALL_CONFIRMED;
        }

        /* 超时恢复 */
        if (f->timestamp - fall_start_ts > 2000) { // 2 秒
            fall_state = 0;
        }
    }

    /* 4. 姿态异常（长时间倾斜） */
    float z_ratio = fabsf(f->az) / acc_norm;
    if (z_ratio < 0.5f && gyro_norm < STILL_ROT_TH) {
        return MOTION_TILT_ABNORMAL;
    }

    return MOTION_NORMAL;
}
