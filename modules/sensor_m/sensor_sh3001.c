#include "sensor_accel.h"
#include "sensor_gyro.h"
#include "sensor_sh3001.h"

void sh3001_init(void){

    accel_init();  // 初始化加速度计
    gyro_init();   // 初始化陀螺仪

}


void sh3001_read(SH3001_Data *data){

    if (!data) return;

    // 读取加速度计数据
    accel_read(&data->ax, &data->ay, &data->az);

    // 读取陀螺仪数据
    gyro_read(&data->gx, &data->gy, &data->gz);

}
