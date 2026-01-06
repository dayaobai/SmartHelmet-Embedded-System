#include "video_arm_capture.h"
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>
#include <sys/ioctl.h>
#include <linux/videodev2.h>
#include <sys/mman.h>
#include <errno.h>


static int xioctl(int fd, int request, void* arg) {
    int r;
    do {
        r = ioctl(fd, request, arg);
    } while (r == -1 && errno == EINTR);
    return r;
}

// 打开相机设备
int open_camera(const char* device, int* fd) {
    *fd = open(device, O_RDWR);
    return (*fd < 0) ? -1 : 0;
}



int setv4l2(int fd){
    // 设置格式 - 多平面 NV12
    struct v4l2_format fmt;
    CLEAR(fmt);
    fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    fmt.fmt.pix_mp.width = WIDTH;
    fmt.fmt.pix_mp.height = HEIGHT;
    fmt.fmt.pix_mp.pixelformat = V4L2_PIX_FMT_NV12;
    fmt.fmt.pix_mp.field = V4L2_FIELD_NONE;

    if (xioctl(fd, VIDIOC_S_FMT, &fmt) < 0) {
        perror("设置格式失败");
        close(fd);
        return -1;
    }
    return 0;

}



int init_mmap(int fd, Buffer* buffers) {
    // 请求缓冲区
    // 向驱动申请若干个视频帧缓冲区，让驱动为我们准备一组可以被反复使用的帧缓存空间。
    struct v4l2_requestbuffers req;
    memset(&req, 0, sizeof(req));
    req.count = BUFFER_COUNT;
    req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    req.memory = V4L2_MEMORY_MMAP;


    if (xioctl(fd, VIDIOC_REQBUFS, &req) == -1) {
        perror("请求缓冲区失败");   
        close(fd);    
        return -1;
    }
    if (req.count < BUFFER_COUNT) {
        fprintf(stderr, "缓冲区数量不足\n");
        close(fd);
        return -1;
    }

    // 映射缓冲区
    // 通过内存映射（mmap）将驱动内部的缓冲区地址映射到用户空间，用户程序可以直接读写这些缓冲区，而无需拷贝
    for (int i = 0; i < BUFFER_COUNT; ++i) {
        struct v4l2_plane planes[VIDEO_MAX_PLANES];
        memset(planes, 0, sizeof(planes));


        struct v4l2_buffer buf;
        memset(&buf, 0, sizeof(buf));
        buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
        buf.memory = V4L2_MEMORY_MMAP;
        buf.index = i;
        buf.length = VIDEO_MAX_PLANES;
        buf.m.planes = planes;

        
        
        if (xioctl(fd, VIDIOC_QUERYBUF, &buf) == -1){
            perror("查询缓冲区失败");
            close(fd);
            return -1;
        }

        buffers[i].length = planes[0].length;
        buffers[i].start = mmap(NULL, planes[0].length, PROT_READ | PROT_WRITE, MAP_SHARED, fd, planes[0].m.mem_offset);
        if (buffers[i].start == MAP_FAILED){
            perror("mmap失败");
            close(fd);
            return -1;
        }
        

        struct v4l2_buffer buf2;
        struct v4l2_plane planes2[VIDEO_MAX_PLANES];
        CLEAR(buf2);
        memset(planes2, 0, sizeof(planes2));

        buf2.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
        buf2.memory = V4L2_MEMORY_MMAP;
        buf2.index = i;
        buf2.length = VIDEO_MAX_PLANES;
        buf2.m.planes = planes2;

        // 入队缓冲区
        // 将缓冲区放入“采集队列”，通知驱动可以开始填充数据（也就是开始采集帧）
        // 你映射好一批缓冲区之后，还要把它们一个个“交还”给驱动填充数据，这就需要入队
        if (xioctl(fd, VIDIOC_QBUF, &buf2) == -1){
            perror("放入缓冲区失败");
            close(fd);
            return -1;
        }
    }

    return 0;
}


// 启动视频流
int start_capture(int fd) {
    enum v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    return xioctl(fd, VIDIOC_STREAMON, &type);
}


// 1. 获取一帧图像（从驱动）
int read_frame(int fd, Buffer* buffers, uint8_t** frame_data, int* frame_size, struct v4l2_buffer* out_buf) {
    struct v4l2_plane planes[VIDEO_MAX_PLANES];
    memset(planes, 0, sizeof(planes));
    struct v4l2_buffer buf = {
        .type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE,
        .memory = V4L2_MEMORY_MMAP,
        .length = VIDEO_MAX_PLANES,
        .m.planes = planes
    };

    if (xioctl(fd, VIDIOC_DQBUF, &buf) == -1){
        perror("出队缓冲区失败");
    }
    

    *frame_data = buffers[buf.index].start;
    *frame_size = buf.bytesused;
    *out_buf = buf;


    return 0;
}

// 函数qbuf用于将缓冲区入队
int qqbuf(int fd, struct v4l2_buffer buf) {
    // 调用xioctl函数将缓冲区入队
    if (xioctl(fd, VIDIOC_QBUF, &buf) == -1){
        // 如果入队失败，输出错误信息
        perror("入队缓冲区失败");
        return -1;
    }
    // 返回0表示成功
    return 0;

}


// 停止视频捕获
void stop_capture(int fd) {
    // 定义缓冲区类型为视频捕获多平面
    enum v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    // 调用xioctl函数，停止视频流
    xioctl(fd, VIDIOC_STREAMOFF, &type);
}

void close_camera(int fd, Buffer* buffers) {
    for (int i = 0; i < BUFFER_COUNT; ++i) {
        munmap(buffers[i].start, buffers[i].length);
    }
    close(fd);
}


// void record_video_main(RecorderConfig* config){

//     int fd;
//     Buffer buffers[BUFFER_COUNT];


//     // 1. 打开相机设备
//     fd =  open_camera(config->input_device, fd);
//     if (fd < 0) {
//         fprintf(stderr, "打开相机设备失败\n");
//         return;
//     }


//     // 2. 设置格式
//     int ret = setv4l2(fd);
//     if (ret < 0)
//     {
//         fprintf(stderr, "设置格式失败\n");
//         close_camera(fd, buffers);
//     }
    
//     // 3. 申请、映射、入队缓冲区
//     if (init_mmap(fd, buffers) < 0) {
//         fprintf(stderr, "初始化内存映射失败\n");
//         close_camera(fd, buffers);
//         return;
//     }

//     // 4. 启动视频流
//     if (start_capture(fd) < 0) {
//         fprintf(stderr, "启动视频流失败\n");
//         close_camera(fd, buffers);
//         return;
//     }

//     // 循环读取帧
//     uint8_t* frame_data;
//     int frame_size;
//     while (read_frame(fd, buffers, &frame_data, &frame_size) == 0) {
//         // 处理帧数据
//         // ...


//         // 编码



//         // 处理完帧数据后，需要将帧数据重新入队，以便驱动可以继续填充下一帧数据
//         // 释放帧数据
//         // ...
//     }

//     // 停止视频流
//     stop_capture(fd);
    
//     // 关闭相机设备
//     close_camera(fd, buffers);








// }