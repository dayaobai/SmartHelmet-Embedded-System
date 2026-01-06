#ifndef FFMPEG_ENCODER_H
#define FFMPEG_ENCODER_H

#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include "stream.h"
typedef struct {
    AVFormatContext *fmt_ctx;
    AVCodecContext *enc_ctx;
    AVCodecContext *dec_ctx;
    AVStream *stream;
    int width;
    int height;
    int64_t pts; // 当前帧的pts
} FFmpegEncoderContext;

// 初始化编码器（打开输出文件）
int ffmpeg_encoder_init(FFmpegEncoderContext *ctx, const char *output_file, int width, int height);

// // 解码MJPEG数据，编码为H264写文件
// int ffmpeg_encode_frame(FFmpegEncoderContext *ctx, uint8_t *data, int sizes);

// 关闭编码器，释放资源
void ffmpeg_encoder_close(FFmpegEncoderContext *ctx);

// // flush 编码器（send NULL + while receive）
// void ffmpeg_encoder_flush(FFmpegEncoderContext *ctx);

int ffmpeg_encode_frame_auto(FFmpegEncoderContext *ctx, RTMPPusherContext *rtmp, uint8_t *data, int size);

void ffmpeg_encoder_flush_auto(FFmpegEncoderContext *ctx, RTMPPusherContext *rtmp);

#endif
