#ifndef VIDEO_ARM_CAPTURE_H
#define VIDEO_ARM_CAPTURE_H

#include <stdint.h>

#include <stddef.h>
#include <linux/videodev2.h>

#define WIDTH 640
#define HEIGHT 480
#define BUFFER_COUNT 4
#define CLEAR(x) memset(&(x), 0, sizeof(x))

typedef struct Buffer{
    void* start;
    size_t length;
} Buffer;


// 录制器配置结构体
typedef struct {
    const char* input_device;      // 输入设备路径，例如 "/dev/video0"
    const char* output_filename;   // 输出文件名，例如 "output.mp4"
    int width;                     // 视频宽度
    int height;                    // 视频高度
    int fps;                       // 帧率
    int frame_count;               // 总共录制帧数
} RecorderConfig;

void record_video_main(RecorderConfig* config);





int open_camera(const char* device, int* fd);
int setv4l2(int fd);
int init_mmap(int fd, Buffer* buffers);
int start_capture(int fd);
int read_frame(int fd, Buffer* buffers, uint8_t** frame_data, int* frame_size, struct v4l2_buffer* out_buf);
int qqbuf(int fd, struct v4l2_buffer buf);
void stop_capture(int fd);
void close_camera(int fd, Buffer* buffers);


#endif // VIDEO_ARM_RECORDER_H
