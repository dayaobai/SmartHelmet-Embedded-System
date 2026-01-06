#ifndef VIDEO_RECORDER_H
#define VIDEO_RECORDER_H

#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavdevice/avdevice.h>
#include <libswscale/swscale.h>
#include <libavutil/imgutils.h>

// 录制器配置结构体
typedef struct {
    const char* input_device;      // 输入设备路径，例如 "/dev/video0"
    const char* output_filename;   // 输出文件名，例如 "output.mp4"
    int width;                     // 视频宽度
    int height;                    // 视频高度
    int fps;                       // 帧率
    int frame_count;               // 总共录制帧数
} RecorderConfig;

// 打开摄像头输入设备
AVFormatContext* open_input_device(const char* device, int* video_stream_index);

// 初始化解码器
AVCodecContext* init_decoder(AVFormatContext* input_ctx, int video_stream_index);

// 初始化编码器
AVCodecContext* init_encoder(int width, int height, AVRational time_base, AVRational framerate);

// 初始化输出文件格式和流
AVFormatContext* init_output_file(const char* filename, AVCodecContext* encoder_ctx, AVStream** out_stream);

// 初始化图像转换器
struct SwsContext* init_sws(AVCodecContext* decoder_ctx, AVCodecContext* encoder_ctx);

// 视频录制主循环
void record_video_loop(int frame_total, int fps, AVFormatContext* input_ctx, int video_stream_index,
                       AVCodecContext* decoder_ctx, AVCodecContext* encoder_ctx,
                       AVFormatContext* out_fmt_ctx, AVStream* out_stream,
                       struct SwsContext* sws_ctx);

// 释放所有资源
void free_resources(AVFormatContext* input_ctx, AVFormatContext* out_fmt_ctx,
                    AVCodecContext* decoder_ctx, AVCodecContext* encoder_ctx,
                    struct SwsContext* sws_ctx);

// 录制主函数，供外部调用
int record_video_main(const RecorderConfig* config);

#endif // VIDEO_RECORDER_H
