#include "v4l2_capture.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <stdint.h>


int v4l2_capture_open(V4L2CaptureContext *ctx,
                      const char *device,
                      int width,
                      int height)
{
    struct v4l2_format fmt;
    struct v4l2_requestbuffers req;
    struct v4l2_capability cap;
    enum v4l2_buf_type type;
    uint32_t i;

    memset(ctx, 0, sizeof(*ctx));

    ctx->fd = open(device, O_RDWR );
    if (ctx->fd < 0) {
        perror("open fd");
        return -1;
    }


    if (ioctl(ctx->fd, VIDIOC_QUERYCAP, &cap) < 0 ||
        !(cap.capabilities & V4L2_CAP_VIDEO_CAPTURE) ||
        !(cap.capabilities & V4L2_CAP_STREAMING)) {
        fprintf(stderr, "设备不支持视频采集或流模式\n");
        goto error;
    }

    memset(&fmt, 0, sizeof(fmt));
    fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    fmt.fmt.pix.width = width;
    fmt.fmt.pix.height = height;
    fmt.fmt.pix.pixelformat = V4L2_PIX_FMT_MJPEG;
    fmt.fmt.pix.field = V4L2_FIELD_NONE;

    if (ioctl(ctx->fd, VIDIOC_S_FMT, &fmt) < 0 ||
        fmt.fmt.pix.pixelformat != V4L2_PIX_FMT_MJPEG) {
        fprintf(stderr, "设置 MJPEG 格式失败\n");
        goto error;
    }

    // 申请缓冲区（VIDIOC_REQBUFS）
    memset(&req, 0, sizeof(req));
    req.count = 4;
    req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    req.memory = V4L2_MEMORY_MMAP;

    if (ioctl(ctx->fd, VIDIOC_REQBUFS, &req) < 0 || req.count < 2) {
        fprintf(stderr, "申请缓冲区失败\n");
        goto error;
    }

    // 分配用户态指针数组
    ctx->buffer_count = req.count;
    ctx->buffers = calloc(req.count, sizeof(void *));
    ctx->buffer_lengths = calloc(req.count, sizeof(size_t));

    //循环初始化每个缓冲区
    for (i = 0; i < req.count; i++) {
        struct v4l2_buffer buf = {
            .type = V4L2_BUF_TYPE_VIDEO_CAPTURE,
            .memory = V4L2_MEMORY_MMAP,
            .index = i,
        };

        if (ioctl(ctx->fd, VIDIOC_QUERYBUF, &buf) < 0)
            goto error;

        ctx->buffer_lengths[i] = buf.length;
        ctx->buffers[i] = mmap(NULL, buf.length,
                               PROT_READ | PROT_WRITE,
                               MAP_SHARED, ctx->fd, buf.m.offset);

        if (ctx->buffers[i] == MAP_FAILED)
            goto error;

        ioctl(ctx->fd, VIDIOC_QBUF, &buf);
    }

    // 开启视频流（VIDIOC_STREAMON）
    type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (ioctl(ctx->fd, VIDIOC_STREAMON, &type) < 0)
        goto error;

    return 0;

error:
    /* 这里应统一释放资源（munmap / free / close） */
    v4l2_capture_close(ctx);
    return -1;
}


int v4l2_capture_read_frame(V4L2CaptureContext *ctx, int *index, size_t *size) {
    struct v4l2_buffer buf;

    memset(&buf, 0, sizeof(buf));
    buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    buf.memory = V4L2_MEMORY_MMAP;
 
    if (ioctl(ctx->fd, VIDIOC_DQBUF, &buf) < 0) {
        perror("读取帧失败");
        return -1;
    }

    *index = buf.index;
    *size = buf.bytesused;
 
    return 0;
}

int v4l2_capture_queue_buffer(V4L2CaptureContext *ctx, int index) {
    struct v4l2_buffer buf;
    memset(&buf, 0, sizeof(buf));
    buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    buf.memory = V4L2_MEMORY_MMAP;
    buf.index = index;

    if (ioctl(ctx->fd, VIDIOC_QBUF, &buf) < 0) {
        perror("重新入队缓冲区失败");
        return -1;
    }
    return 0;
}

void v4l2_capture_close(V4L2CaptureContext *ctx) {
    enum v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    ioctl(ctx->fd, VIDIOC_STREAMOFF, &type);

    for (int i = 0; i < ctx->buffer_count; i++) {
        munmap(ctx->buffers[i], ctx->buffer_lengths[i]);
    }

    free(ctx->buffers);
    free(ctx->buffer_lengths);
    close(ctx->fd);
}
