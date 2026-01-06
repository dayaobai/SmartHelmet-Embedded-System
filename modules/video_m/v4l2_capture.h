#ifndef V4L2_CAPTURE_H
#define V4L2_CAPTURE_H

#include <linux/videodev2.h>
#include <stddef.h>


typedef struct {
    int fd;
    void **buffers;
    size_t *buffer_lengths;
    int buffer_count;
    int width;
    int height;
} V4L2CaptureContext;

// 打开摄像头并初始化缓冲区
int v4l2_capture_open(V4L2CaptureContext *ctx, const char *device, int width, int height);

// 读取一帧数据，返回缓冲区索引和大小
int v4l2_capture_read_frame(V4L2CaptureContext *ctx, int *index, size_t *size);

// 重新入队缓冲区
int v4l2_capture_queue_buffer(V4L2CaptureContext *ctx, int index);

// 关闭摄像头，释放资源
void v4l2_capture_close(V4L2CaptureContext *ctx);

#endif
