#include "ffmpeg_encoder.h"
#include <libswscale/swscale.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


#define DECODEC_NAME "mjpeg"
#define ENCODEC_NAME "h264_rkmpp"


static struct SwsContext *sws_ctx = NULL;
static AVFrame *frame_yuv420p = NULL;

int ffmpeg_encoder_init(FFmpegEncoderContext *ctx, const char *output_file, int width, int height) {
    
    avformat_network_init();
    
    ctx->pts = 0;
    ctx->width = width;
    ctx->height = height;


    avformat_alloc_output_context2(&ctx->fmt_ctx, NULL, NULL, output_file);
    if (!ctx->fmt_ctx) {
        fprintf(stderr, "无法创建输出上下文\n");
        return -1;
    }

    // 1. 找到编码器
    const AVCodec *codec = avcodec_find_encoder_by_name(ENCODEC_NAME);
    if (!codec) {
        fprintf(stderr, "找不到 h264_rkmpp 编码器\n");
        return -1;
    }
    

    // 2. 分配编码器上下文
    ctx->enc_ctx = avcodec_alloc_context3(codec);
    if (!ctx->enc_ctx) {
        fprintf(stderr, "创建编码器上下文失败\n");
        return -1;
    }



    // 3. 设置参数
    // ctx->enc_ctx->codec_id = AV_CODEC_ID_H264;
    ctx->enc_ctx->width = width;
    ctx->enc_ctx->height = height;
    ctx->enc_ctx->pix_fmt = AV_PIX_FMT_YUV420P;
    ctx->enc_ctx->time_base = (AVRational){1, 30};
    ctx->enc_ctx->thread_count = 4; // 提高软件编码速度

    if (ctx->fmt_ctx->oformat->flags & AVFMT_GLOBALHEADER)
        ctx->enc_ctx->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;

    // 4. 打开编码器
    if (avcodec_open2(ctx->enc_ctx, codec, NULL) < 0) {
        fprintf(stderr, "打开编码器失败\n");
        return -1;
    }

    // 5. 新建流并复制参数
    ctx->stream = avformat_new_stream(ctx->fmt_ctx, NULL);

    if (!ctx->stream) {
        fprintf(stderr, "无法创建流\n");
        return -1;
    }

    // 把编码器参数拷贝到 stream
    avcodec_parameters_from_context(ctx->stream->codecpar, ctx->enc_ctx);

    // 设置时间基
    ctx->stream->time_base = ctx->enc_ctx->time_base;



    // 6. 打开文件 & 写头
    if (!(ctx->fmt_ctx->oformat->flags & AVFMT_NOFILE)) {
        if (avio_open(&ctx->fmt_ctx->pb, output_file, AVIO_FLAG_WRITE) < 0) {
            fprintf(stderr, "打开输出文件失败\n");
            return -1;
        }
    }

    // 把输出容器的头信息写进文件或网络流
    int ret = avformat_write_header(ctx->fmt_ctx, NULL);
    if (ret < 0) {
        fprintf(stderr, "Error occurred when opening output file: %s\n", av_err2str(ret));
        return ret;  // 或者做其它错误处理
    }
    

    // 初始化MJPEG解码器
    const AVCodec *jpeg_codec = avcodec_find_decoder_by_name(DECODEC_NAME);
    if (!jpeg_codec) {
        fprintf(stderr, "找不到 MJPEG 解码器\n");
        return -1;
    }


    ctx->dec_ctx = avcodec_alloc_context3(jpeg_codec);
    if (!ctx->dec_ctx) {
        fprintf(stderr, "创建MJPEG解码器失败\n");
        return -1;
    }

    // 建议你在初始化 MJPEG 解码器后加一句（防止时间错乱）：
    ctx->dec_ctx->time_base = (AVRational){1, 30};


    if (avcodec_open2(ctx->dec_ctx, jpeg_codec, NULL) < 0) {
        fprintf(stderr, "打开MJPEG解码器失败\n");
        return -1;
    }

    // 初始化转换上下文
    sws_ctx = sws_getContext(width, height, AV_PIX_FMT_YUVJ422P,
                            width, height, AV_PIX_FMT_YUV420P,
                            SWS_BICUBIC, NULL, NULL, NULL);
    if (!sws_ctx) {
        fprintf(stderr, "无法创建转换上下文\n");
        return -1;
    }

    // 申请YUV420P帧缓存
    frame_yuv420p = av_frame_alloc();
    if (!frame_yuv420p) {
        fprintf(stderr, "无法分配 YUV420P 帧\n");
        return -1;
    }
    frame_yuv420p->format = AV_PIX_FMT_YUV420P;
    frame_yuv420p->width = width;
    frame_yuv420p->height = height;
    
    if (av_frame_get_buffer(frame_yuv420p, 32) < 0) {
        fprintf(stderr, "无法分配帧数据缓冲区\n");
        av_frame_free(&frame_yuv420p);
        return -1;
    }

    return 0;
}

// int ffmpeg_encode_frame(FFmpegEncoderContext *ctx, uint8_t *data, int size) {
    
//     AVPacket pkt;
//     av_init_packet(&pkt);

//     pkt.data = data;
//     pkt.size = size;
 
//     // 解码MJPEG帧
//     int ret = avcodec_send_packet(ctx->dec_ctx, &pkt);
//     if (ret < 0) {
//         fprintf(stderr, "发送MJPEG包失败\n");
//         return -1;
//     }
 
//     AVFrame *frame = av_frame_alloc();
//     if (!frame) return -1;
 
//     ret = avcodec_receive_frame(ctx->dec_ctx, frame);
//     // 解码失败要「跳过帧」，不是 return -1
//     if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) {
//         av_frame_free(&frame);
//         return 0; // 需要更多数据
//     } 
//     if (ret < 0) {
//         av_frame_free(&frame);
        
//         printf("MJPEG decode packet error, skipping frame");
//         return 0; // 跳过本帧
//     }

//     // 转换前确保 frame_yuv420p 可写
//     if (av_frame_make_writable(frame_yuv420p) < 0) {
//         av_frame_free(&frame);
//         return -1;
//     }

//     // 转换为YUV420P
//     sws_scale(sws_ctx,
//               (const uint8_t * const*)frame->data, frame->linesize,
//               0, ctx->height,
//               frame_yuv420p->data, frame_yuv420p->linesize);

//     // ⭐ 关键：设置 PTS（就在这里）
//     frame_yuv420p->pts = ctx->pts++;

//     av_frame_free(&frame);

//     // 编码为H264
//     ret = avcodec_send_frame(ctx->enc_ctx, frame_yuv420p);
//     if (ret < 0) {
//         fprintf(stderr, "发送帧给编码器失败\n");
//         return -1;
//     }

//     while (ret >= 0) {
//         AVPacket enc_pkt;
//         av_init_packet(&enc_pkt);
//         enc_pkt.data = NULL;
//         enc_pkt.size = 0;

//         ret = avcodec_receive_packet(ctx->enc_ctx, &enc_pkt);
//         if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) {
//             av_packet_unref(&enc_pkt);
//             break;
//         } else if (ret < 0) {
//             fprintf(stderr, "编码失败\n");
//             av_packet_unref(&enc_pkt);
//             return -1;
//         }
//         // ⭐ 关键 1：绑定 stream
//         enc_pkt.stream_index = ctx->stream->index;
//         // ⭐ 关键 2：时间基转换
//         av_packet_rescale_ts(
//             &enc_pkt,
//             ctx->enc_ctx->time_base,
//             ctx->stream->time_base
//         );

//         // 写mp4
//         av_interleaved_write_frame(ctx->fmt_ctx, &enc_pkt);

//         // 推RTMP
//         rtmp_push_h264(&enc_pkt);
        
//         av_packet_unref(&enc_pkt);
//     }

//     return 0;
// }


int ffmpeg_encode_frame_auto(FFmpegEncoderContext *ctx, RTMPPusherContext *rtmp, uint8_t *data, int size) {
    AVPacket pkt;
    av_init_packet(&pkt);
    pkt.data = data;
    pkt.size = size;

    // 1️⃣ 解码 MJPEG 帧
    int ret = avcodec_send_packet(ctx->dec_ctx, &pkt);
    if (ret < 0) {
        fprintf(stderr, "发送MJPEG包失败\n");
        return -1;
    }

    AVFrame *frame = av_frame_alloc();
    if (!frame) return -1;

    ret = avcodec_receive_frame(ctx->dec_ctx, frame);
    if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) {
        av_frame_free(&frame);
        return 0; // 需要更多数据
    }
    if (ret < 0) {
        av_frame_free(&frame);
        fprintf(stderr, "MJPEG decode error, skipping frame\n");
        return 0; // 跳过
    }

    // 2️⃣ 转换为 YUV420P
    if (av_frame_make_writable(frame_yuv420p) < 0) {
        av_frame_free(&frame);
        return -1;
    }

    // 把 MJPEG 解码出来的 YUVJ422P 转成 YUV420P
    // 解码帧 → 编码器可用帧 的关键转换
    sws_scale(sws_ctx,
              (const uint8_t * const*)frame->data, frame->linesize,
              0, ctx->height,
              frame_yuv420p->data, frame_yuv420p->linesize);

    
    frame_yuv420p->pts = av_rescale_q(ctx->pts++, (AVRational){1,30}, ctx->enc_ctx->time_base);

    av_frame_free(&frame);

    // 3️⃣ 发送到编码器
    ret = avcodec_send_frame(ctx->enc_ctx, frame_yuv420p);
    if (ret < 0) {
        fprintf(stderr, "发送帧给编码器失败\n");
        return -1;
    }

    // 4️⃣ 获取编码器输出
    while (1) {
        AVPacket enc_pkt;
        av_init_packet(&enc_pkt);
        enc_pkt.data = NULL;
        enc_pkt.size = 0;

        ret = avcodec_receive_packet(ctx->enc_ctx, &enc_pkt);
        if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) {
            av_packet_unref(&enc_pkt);
            break;
        } else if (ret < 0) {
            fprintf(stderr, "编码失败\n");
            av_packet_unref(&enc_pkt);
            return -1;
        }

        // 把编码器时间戳换算成流时间戳（保证播放同步）
        av_packet_rescale_ts(&enc_pkt, ctx->enc_ctx->time_base, ctx->stream->time_base);

        // 设置流索引
        enc_pkt.stream_index = ctx->stream->index;

        // 写入 MP4 文件
        ret = av_interleaved_write_frame(ctx->fmt_ctx, &enc_pkt);
        if (ret < 0) {
            fprintf(stderr, "写入 MP4 失败: %s\n", av_err2str(ret));
        }

        // 推送 RTMP（如果传入了上下文）
        if (rtmp) {
            rtmp_push_h264(rtmp, &enc_pkt);
        }

        av_packet_unref(&enc_pkt);
    }

    return 0;
}



// 关闭编码器 + fmt_ctx
void ffmpeg_encoder_close(FFmpegEncoderContext *ctx) {
    if (!ctx) return;

    if (ctx->fmt_ctx) {
        if (!(ctx->fmt_ctx->oformat->flags & AVFMT_NOFILE) && ctx->fmt_ctx->pb) {
            avio_closep(&ctx->fmt_ctx->pb);   // 关闭 IO
        }
        avformat_free_context(ctx->fmt_ctx);
        ctx->fmt_ctx = NULL;
    }

    if (ctx->enc_ctx) avcodec_free_context(&ctx->enc_ctx);
    if (ctx->dec_ctx) avcodec_free_context(&ctx->dec_ctx);

    if (sws_ctx) {
        sws_freeContext(sws_ctx);
        sws_ctx = NULL;
    }

    if (frame_yuv420p) {
        av_frame_free(&frame_yuv420p);
        frame_yuv420p = NULL;
    }

    printf("Encoder closed safely\n");
}


// void ffmpeg_encoder_flush(FFmpegEncoderContext *ctx)
// {
//     // 发送 NULL 表示 flush 编码器
//     avcodec_send_frame(ctx->enc_ctx, NULL);

//     while (1) {
//         AVPacket pkt;
//         av_init_packet(&pkt);

//         int ret = avcodec_receive_packet(ctx->enc_ctx, &pkt);
//         if (ret == AVERROR_EOF || ret == AVERROR(EAGAIN)) {
//             av_packet_unref(&pkt);
//             break;
//         }

//         pkt.stream_index = ctx->stream->index;

//         // 时间戳转换
//         av_packet_rescale_ts(&pkt,
//                              ctx->enc_ctx->time_base,
//                              ctx->stream->time_base);

//         // 写MP4文件
//         av_interleaved_write_frame(ctx->fmt_ctx, &pkt);

//         // 推流
//         rtmp_push_h264(&pkt);
        
//         // 释放 packet 内部数据
//         av_packet_unref(&pkt);
//     }
// }


void ffmpeg_encoder_flush_auto(FFmpegEncoderContext *ctx, RTMPPusherContext *rtmp)
{
    int ret;

    // 1️⃣ 发送 NULL 表示 flush 编码器
    ret = avcodec_send_frame(ctx->enc_ctx, NULL);
    if (ret < 0) {
        fprintf(stderr, "flush send_frame failed: %s\n", av_err2str(ret));
        return;
    }

    // 2️⃣ 循环接收编码器输出
    while (1) {
        AVPacket pkt;
        av_init_packet(&pkt);
        pkt.data = NULL;
        pkt.size = 0;
printf("66666\n");
        ret = avcodec_receive_packet(ctx->enc_ctx, &pkt);
printf("3333333\n");
        if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) {
            av_packet_unref(&pkt);
            printf("4444\n");
            break;  // 编码器输出完毕
        } else if (ret < 0) {
            fprintf(stderr, "flush receive_packet failed: %s\n", av_err2str(ret));
            av_packet_unref(&pkt);
            printf("9999999\n");
            break;
        }
printf("55555\n");
        // 3️⃣ 时间戳转换到 MP4 流的 time_base
        av_packet_rescale_ts(&pkt, ctx->enc_ctx->time_base, ctx->stream->time_base);

        // 4️⃣ 绑定流索引
        pkt.stream_index = ctx->stream->index;

        // 5️⃣ 写入 MP4
        ret = av_interleaved_write_frame(ctx->fmt_ctx, &pkt);
        if (ret < 0) {
            fprintf(stderr, "flush write MP4 failed: %s\n", av_err2str(ret));
        }
printf("77777\n");
        // 6️⃣ 推送 RTMP
        if (rtmp) {
            ret = rtmp_push_h264(rtmp, &pkt);
            if (ret < 0) {
                fprintf(stderr, "flush push RTMP failed\n");
            }
        }
printf("8888\n");
        // 7️⃣ 释放 packet 内部数据
        av_packet_unref(&pkt);
    }
}