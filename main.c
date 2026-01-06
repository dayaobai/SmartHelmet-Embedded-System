#include <stdio.h>
#include <sys/time.h>
#include <string.h>
#include <unistd.h>
#include <stdlib.h>
#include <fcntl.h>
#include <sys/epoll.h>
#include <sys/mman.h>
#include <time.h>
#include <pthread.h>
#include <linux/videodev2.h>
#include <stdbool.h>   // 需要加这个

// #include "modules/mqtt/my_mqtt.h"
// //#include "modules/video_capture/video_arm_encode.h"
// #include "modules/sensor/sensor_sh3001.h"
// //#include "modules/video_capture/video_arm_capture.h"


#include "modules/video_m/v4l2_capture.h"
#include "modules/video_m/ffmpeg_encoder.h"
#include "modules/video_m/stream.h"

#include "modules/sensor_m/sensor_sh3001.h"


// 硬件配置参数


#define IMU_DEV "/dev/iio:device0"
#define GPS_DEV "/dev/ttyS3"
#define SENSOR_DEV "/dev/i2c-1"
#define EPOLL_MAX_EVENTS 16
#define NUM_VIDEO_BUFFERS 4


struct v4l2_buffer buf; // 采集一帧的v4l2_buffer结构体变量

#define TEST_TOPIC "/user/mydevice/test"


// 视频结构体
typedef struct {
    void* start;
    size_t length;
    struct timeval timestamp;
} VideoBuffer;



// IMU结构体
typedef struct {
    float accel[3];
    float gyro[3];
    float mag[3];
    float temp;
    uint64_t timestamp;
} IMUData;


// GPS结构体
typedef struct {
    double latitude;
    double longitude;
    double altitude;
    float speed;
    uint64_t timestamp;
} GPSData;


typedef struct {
    int type;       // 0:视频, 1:IMU, 2:GPS, 3:网络数据
    void* data;     // 指向数据的指针
    size_t size;    // 数据大小
    uint64_t timestamp;
} Task;

// 全局结构体管理资源
typedef struct {
    // Epoll 相关
    int epoll_fd;
    
    // 视频采集
    int video_fd;
    VideoBuffer video_buffers[NUM_VIDEO_BUFFERS];
    
    // IMU/传感器
    int imu_fd;
    int sensor_fd;
    
    // GPS
    int gps_fd;
    
    // 网络
    int network_fd;
    
    // 任务队列 (实际项目应使用无锁环形缓冲区)
    pthread_mutex_t video_queue_mutex;
    pthread_cond_t video_queue_cond;
    Task* video_queue;
    int video_queue_size;
    
    pthread_mutex_t sensor_queue_mutex;
    pthread_cond_t sensor_queue_cond;
    Task* sensor_queue;
    int sensor_queue_size;
    
    pthread_mutex_t gps_queue_mutex;
    pthread_cond_t gps_queue_cond;
    Task* gps_queue;
    int gps_queue_size;
    
    // 控制标志
    volatile int running;
} AppContext;


// 网络连接状态
bool is_connect = false;

// 录制器配置结构体
typedef struct {
    const char* input_device;      // 输入设备路径，例如 "/dev/video0"
    const char* output_filename;   // 输出文件名，例如 "output.mp4"
    int width;                     // 视频宽度
    int height;                    // 视频高度
    int fps;                       // 帧率
    int frame_count;               // 总共录制帧数
    const char* cam_name; //
} RecorderConfig;



// ========================= 全局上下文 ========================
void* dispatcher_thread(void* arg){
    (void)arg;  // 显式忽略参数，消除警告
    printf("dispatcher_thread start\n");
    return NULL;
}


// ===================== 视频处理线程 ========================
void* video_thread(void* arg){

    (void)arg;  // 显式忽略参数，消除警告

    printf("video_thread start\n");

    // 设置录制参数
    RecorderConfig config = {
        .input_device = "/dev/video9",      // 摄像头设备
        .output_filename = "output.mp4",    // 输出文件
        .width = 640,                         // 分辨率宽度
        .height = 480,                        // 分辨率高度
        .fps = 30,                            // 帧率()
        .frame_count = 2000,                    // 录制帧数
        .cam_name = "cam0"
    };





/*********** 文件保存设置***********************/
    // 保存的目标路径
    const char *dir_path = "/home/wxm/my/test/project001/output_file";

    // 生成时间字符串
    char output_file[128];
    time_t t = time(NULL);
    struct tm *tm_info = localtime(&t);
    strftime(output_file, sizeof(output_file), "%Y%m%d_%H%M%S", tm_info);

    // 拼接完整路径和文件名
    char final_filename[512];
    snprintf(final_filename, sizeof(final_filename),
            "%s/%s_%dx%d_%dfps_%s.mp4",
            dir_path,                  // 目录路径
            config.cam_name,
            config.width,
            config.height,
            config.fps,
            output_file);

/*------------------------------------------------------*/


    V4L2CaptureContext cap_ctx;
    FFmpegEncoderContext enc_ctx;
    RTMPPusherContext rtmp_ctx;


    // 初始化摄像头
    if(v4l2_capture_open(&cap_ctx, 
                        config.input_device, 
                        config.width, 
                        config.height) < 0){
        printf("Failed to open camera\n");
        return NULL;
    }

    // 初始化编码器
    if(ffmpeg_encoder_init(&enc_ctx,
                        final_filename,
                        config.width, 
                        config.height) < 0){
        printf("Failed to initialize encoder\n");
        return NULL;
    }

    // // 初始化 RTMP 推流，传入编码器的 fmt_ctx 和 stream
    // rtmp_pusher_init(&rtmp_ctx, enc_ctx.fmt_ctx, enc_ctx.stream, "rtmp://192.168.137.4/live/mytest");




    printf("正在采集和编码...............................\n");

    for (int i = 0; i < config.frame_count; i++) {

        int idx;
        size_t size;

        if (v4l2_capture_read_frame(&cap_ctx, &idx, &size) < 0) {
            printf("Failed to read frame\n");
            return NULL;
        }
    
  
        ffmpeg_encode_frame_auto(&enc_ctx, NULL, cap_ctx.buffers[idx], size);


        // printf("frame idx=%d, size=%zu\n", idx, size);


        v4l2_capture_queue_buffer(&cap_ctx, idx);

    }

    printf("开始flush\n");
    // 这里：flush 编码器（关键）
    // flush 编码器同时推流
    ffmpeg_encoder_flush_auto(&enc_ctx, &rtmp_ctx);
    printf("结束flush\n");


    
    // rtmp_pusher_close(&rtmp_ctx);
    // printf("结束usher_close\n");

    av_write_trailer(enc_ctx.fmt_ctx); 
    enc_ctx.stream  = NULL;

    // 写 trailer + 关闭
    ffmpeg_encoder_close(&enc_ctx);
    printf("结束encoder_close\n");

    
    v4l2_capture_close(&cap_ctx);
  

    printf("录制结束\n");
    printf("生成的视频文件路径: %s\n", final_filename);
 
    return NULL;
}


// ========================= 传感器线程 ========================
void* sensor_thread(void* arg){
    (void)arg;  // 显式忽略参数，消除警告
    printf("sensor_thread start\n");

    // AppContext* ctx = (AppContext*)arg;
    
    printf("2秒后将初始化传感器.................\n");
    sleep(2);
    printf("开始初始化SH3001.................\n");

    // 初始化传感器
    sh3001_init();

    // 创建数据结构体
    SH3001_Data sensor_data;

    // while (ctx->running) {
    while (1) {
        // 获取当前时间戳
        time_t now = time(NULL);
        struct tm* tm_info = gmtime(&now); // 使用UTC时间
        char time_str[32];
        strftime(time_str, sizeof(time_str), "%Y%m%dT%H%M%SZ", tm_info);



        sh3001_read(&sensor_data);


    //     // 构造 JSON 数据
    //     char json_payload[512];
    //     snprintf(json_payload, sizeof(json_payload),
    //         "{"
    //             "\"services\" : [{"
    //                 "\"service_id\" : \"sh3001_data\","
    //                 "\"properties\" : {"
    //                     "\"accel_x\" : %.2f,"
    //                     "\"accel_y\" : %.2f,"
    //                     "\"accel_z\" : %.2f,"
    //                     "\"gyro_x\" : %.2f,"
    //                     "\"gyro_y\" : %.2f,"
    //                     "\"gyro_z\" : %.2f"
    //                 "},"
    //                 "\"event_time\" : \"%s\""
    //             "}]"
    //         "}",
    //         sensor_data.ax, sensor_data.ay, sensor_data.az,
    //         sensor_data.gx, sensor_data.gy, sensor_data.gz,
    //         time_str
    //     );

    //     if(is_connect){
    //         mqtt_publish_json(TEST_TOPIC, json_payload);
    //         // 日志打印
    //         printf("发送：%s\n", json_payload);
    //     }
    //     else{
    //         printf("未连接到MQTT服务器，无法发送数据\n");
    //     }

    //     // 每1秒发送一次
    //     sleep(1);

        printf(
            "Accel: ax=%+8.4f ay=%+8.4f az=%+8.4f | Gyro: gx=%+8.4f gy=%+8.4f gz=%+8.4f\n",
            sensor_data.ax, sensor_data.ay, sensor_data.az,
            sensor_data.gx, sensor_data.gy, sensor_data.gz
        );

        usleep(50 * 100);
    }


    // mqtt_disconnect();

    // while (ctx->running) {
    //     pthread_mutex_lock(&ctx->sensor_queue_mutex);
    //     while (ctx->sensor_queue_size == 0 && ctx->running) {
    //         pthread_cond_wait(&ctx->sensor_queue_cond, &ctx->sensor_queue_mutex);
    //     }
        
    //     if (!ctx->running) break;
        
    //     // 获取任务 (实际项目应使用环形缓冲区)
    //     Task task = ctx->sensor_queue[0];
    //     memmove(ctx->sensor_queue, ctx->sensor_queue + 1, sizeof(Task) * (--ctx->sensor_queue_size));
    //     pthread_mutex_unlock(&ctx->sensor_queue_mutex);
        
    //     // 处理IMU/传感器数据
    //     if (task.type == 1) {
    //         IMUData* imu = (IMUData*)task.data;
            
    //         // 传感器融合算法 (使用Neon指令优化)
    //         fused_data = sensor_fusion(imu);
            
    //         // 发送到网络线程
    //         send_to_network(ctx, &fused_data, sizeof(fused_data), task.timestamp);
    //     }
    // }

    return NULL;
}


// ===================== GPS线程 ========================
void* gps_thread(void* arg){
    (void)arg;  // 显式忽略参数，消除警告
    printf("gps_thread start\n");

    // 定义电子围栏区域
 
    while (1)
    {
        /* code */

        // 循环解析串口处的GPS数据

        // 解析为带时间戳的GPS数据结构体

        // 若异常触发，则发送报警信息到MQTT服务器
        #if  0
        mqtt_publish_json(TEST_TOPIC, "异常触发，发送报警信息到MQTT服务器");
        #endif



        // 休眠10秒
    }
    


    // 

    return NULL;
}


// ======================== 网络线程 ========================
void* network_thread(void* arg){
    (void)arg;  // 显式忽略参数，消除警告
    printf("network_thread start\n");

    // AppContext* ctx = (AppContext*)arg;
    
    // // 初始化MQTT客户端并连接华为云平台
    // int ret = mqtt_init_and_connect();
    // if(ret < 0){
    //     printf("MQTT初始化失败\n");
    //     return NULL;
    // }

    // is_connect = true;



    // // 订阅主题
    // mqtt_subscribe(TEST_TOPIC);

    // // 发布测试消息
    // mqtt_publish_json(TEST_TOPIC, "Hello, MQTT!");

    
    

    // while (ctx->running) {
    //     // 如果订阅的主题有消息到达，则打印消息内容
    //     // printf("收到消息：%s\n", mqtt_get_message(TEST_TOPIC));

    //     // 实际项目中应有发送缓冲区管理
    //     // 接收网络数据逻辑 (通过epoll)
        
    //     // 发送数据到服务器
    //     // send_data_over_4g(ctx);
        
    //     // 发送心跳包
    //     // send_heartbeat(ctx);
    //     printf("发送心跳包\n");
    //     usleep(100000); // 100ms间隔
    // }
    
    // close(ctx->network_fd);

    return NULL;
}



// ======================== 主线程 ========================
int main()
{
    printf("程序启动.................\n");

    AppContext ctx = {0};
    ctx.running = 1;


    // 初始化互斥锁和条件变量
    pthread_mutex_init(&ctx.video_queue_mutex, NULL);
    pthread_cond_init(&ctx.video_queue_cond, NULL);


    // 创建线程
    pthread_t threads[5];
    pthread_create(&threads[0], NULL, dispatcher_thread, &ctx);  // Epoll分发线程
    pthread_create(&threads[1], NULL, video_thread, &ctx);       // 视频处理
    pthread_create(&threads[2], NULL, sensor_thread, &ctx);      // IMU/传感器处理
    pthread_create(&threads[3], NULL, gps_thread, &ctx);         // GPS处理
    pthread_create(&threads[4], NULL, network_thread, &ctx);     // 网络传输


    // // 主循环 (可处理控制命令等)
    // while (ctx.running) {
    //     sleep(1);
    //     // 检查系统状态、电池电量等
    // }



    // 清理工作
    ctx.running = 0;
    
    // 唤醒所有等待的线程
    pthread_cond_broadcast(&ctx.video_queue_cond);
    // 广播其他条件变量...
    
    // 等待线程结束
    for (int i = 0; i < 5; i++) {
        pthread_join(threads[i], NULL);
    }
    
    // 释放视频缓冲区
    for (int i = 0; i < NUM_VIDEO_BUFFERS; i++) {
        munmap(ctx.video_buffers[i].start, ctx.video_buffers[i].length);
    }
    
    // 关闭文件描述符
    close(ctx.video_fd);
    close(ctx.imu_fd);
    close(ctx.gps_fd);
    close(ctx.network_fd);
    close(ctx.epoll_fd);
    
    // 释放队列内存
    free(ctx.video_queue);
    free(ctx.sensor_queue);
    free(ctx.gps_queue);

    printf("程序结束\n");
    return 0;
}
