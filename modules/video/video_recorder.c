#include "video_recorder.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// 打开摄像头输入设备，返回输入格式上下文指针，并获取视频流索引
AVFormatContext* open_input_device(const char* device, int* video_stream_index) {
    // 查找 v4l2 输入格式（Video4Linux2）
    AVInputFormat* input_format = av_find_input_format("v4l2");
    if (!input_format) {
        fprintf(stderr, "未找到 v4l2 输入格式\n");
        return NULL;
    }

    AVFormatContext* input_ctx = NULL;
    // 打开摄像头设备
    if (avformat_open_input(&input_ctx, device, input_format, NULL) != 0) {
        fprintf(stderr, "无法打开摄像头设备\n");
        return NULL;
    }

    // 获取媒体流信息（如分辨率、帧率等）
    if (avformat_find_stream_info(input_ctx, NULL) < 0) {
        fprintf(stderr, "无法获取输入流信息\n");
        return NULL;
    }

     // 查找视频流在输入流中的索引
    for (unsigned int i = 0; i < input_ctx->nb_streams; i++) {
        if (input_ctx->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) {
            *video_stream_index = i;
            break;
        }
    }

    if (*video_stream_index == -1) {
        fprintf(stderr, "未找到视频流\n");
        return NULL;
    }


    AVStream* in_stream = input_ctx->streams[*video_stream_index];
AVRational input_framerate = in_stream->r_frame_rate;    // 推荐帧率
AVRational avg_framerate = in_stream->avg_frame_rate;    // 平均帧率
printf("摄像头输入流推荐帧率: %d/%d = %f fps\n", input_framerate.num, input_framerate.den,
       (float)input_framerate.num / input_framerate.den);
printf("摄像头输入流平均帧率: %d/%d = %f fps\n", avg_framerate.num, avg_framerate.den,
       (float)avg_framerate.num / avg_framerate.den);

    return input_ctx;
}

// 初始化解码器，返回解码器上下文
AVCodecContext* init_decoder(AVFormatContext* input_ctx, int video_stream_index) {
    // 获取视频流的编解码参数
    AVCodecParameters* codecpar = input_ctx->streams[video_stream_index]->codecpar;
    // 查找对应的解码器
    AVCodec* decoder = avcodec_find_decoder(codecpar->codec_id);
    // 分配解码器上下文
    AVCodecContext* decoder_ctx = avcodec_alloc_context3(decoder);
    // 将参数复制到解码器上下文
    avcodec_parameters_to_context(decoder_ctx, codecpar);
    // 打开解码器
    avcodec_open2(decoder_ctx, decoder, NULL);
    return decoder_ctx;
}

// 初始化编码器，返回编码器上下文
AVCodecContext* init_encoder(int width, int height, AVRational time_base, AVRational framerate) {
    // 查找 H.264 编码器
    AVCodec* encoder = avcodec_find_encoder(AV_CODEC_ID_H264);
    AVCodecContext* encoder_ctx = avcodec_alloc_context3(encoder);
    // 设置编码参数
    encoder_ctx->width = width;
    encoder_ctx->height = height;
    encoder_ctx->pix_fmt = AV_PIX_FMT_YUV420P; // 设置像素格式
    // encoder_ctx->time_base = time_base;        // 设置时间基准
    encoder_ctx->time_base =  (AVRational){1, 90000};
    encoder_ctx->framerate = (AVRational){25, 1};        // 设置帧率

    encoder_ctx->max_b_frames = 0;
encoder_ctx->gop_size = 10; // 关键帧间隔

    // 打开编码器
    avcodec_open2(encoder_ctx, encoder, NULL);
    return encoder_ctx;
}

AVFormatContext* init_output_file(const char* filename, AVCodecContext* encoder_ctx, AVStream** out_stream) {
    AVFormatContext* out_fmt_ctx = NULL;

    // 分配输出格式上下文
    if (avformat_alloc_output_context2(&out_fmt_ctx, NULL, NULL, filename) < 0 || !out_fmt_ctx) {
        fprintf(stderr, "无法分配输出格式上下文\n");
        return NULL;
    }

    // 创建输出流
    *out_stream = avformat_new_stream(out_fmt_ctx, NULL);
    if (!*out_stream) {
        fprintf(stderr, "无法创建输出流\n");
        avformat_free_context(out_fmt_ctx);
        return NULL;
    }

    // 设置输出流的参数
    if (avcodec_parameters_from_context((*out_stream)->codecpar, encoder_ctx) < 0) {
        fprintf(stderr, "设置编码参数失败\n");
        avformat_free_context(out_fmt_ctx);
        return NULL;
    }
    (*out_stream)->time_base = encoder_ctx->time_base;
    // (*out_stream)->time_base = (AVRational){1, 25};
    (*out_stream)->avg_frame_rate = (AVRational){25, 1};

    // 如果需要创建文件（非AVFMT_NOFILE）
    if (!(out_fmt_ctx->oformat->flags & AVFMT_NOFILE)) {
        if (avio_open(&out_fmt_ctx->pb, filename, AVIO_FLAG_WRITE) < 0) {
            fprintf(stderr, "无法打开输出文件 %s\n", filename);
            avformat_free_context(out_fmt_ctx);
            return NULL;
        }
    }

    // 写入文件头信息
    if (avformat_write_header(out_fmt_ctx, NULL) < 0) {
        fprintf(stderr, "写入文件头失败\n");
        if (!(out_fmt_ctx->oformat->flags & AVFMT_NOFILE)) {
            avio_closep(&out_fmt_ctx->pb);
        }
        avformat_free_context(out_fmt_ctx);
        return NULL;
    }

    return out_fmt_ctx;
}


// 初始化图像缩放/格式转换上下文，用于解码后图像转为编码前格式
struct SwsContext* init_sws(AVCodecContext* decoder_ctx, AVCodecContext* encoder_ctx) {
    return sws_getContext(
        decoder_ctx->width, decoder_ctx->height, decoder_ctx->pix_fmt,
        encoder_ctx->width, encoder_ctx->height, encoder_ctx->pix_fmt,
        SWS_BILINEAR, NULL, NULL, NULL
    );
}

// 主录制循环，读取摄像头数据 → 解码 → 转换 → 编码 → 写入文件
void record_video_loop(int frame_total, int fps, AVFormatContext* input_ctx, int video_stream_index,
                       AVCodecContext* decoder_ctx, AVCodecContext* encoder_ctx,
                       AVFormatContext* out_fmt_ctx, AVStream* out_stream,
                       struct SwsContext* sws_ctx) {
    // 分配帧结构
    AVFrame* frame = av_frame_alloc();         // 原始帧
    AVFrame* yuv_frame = av_frame_alloc();     // 转换后 YUV 帧
    yuv_frame->format = encoder_ctx->pix_fmt;
    yuv_frame->width = encoder_ctx->width;
    yuv_frame->height = encoder_ctx->height;
    av_frame_get_buffer(yuv_frame, 32);        // 分配YUV帧数据缓冲

    // 分配编码/解码用的数据包
    AVPacket* pkt = av_packet_alloc();         // 输入包
    AVPacket* enc_pkt = av_packet_alloc();     // 编码后输出包

    int frame_count = 0;
    while (frame_count < frame_total) {
        // 从摄像头读取一帧数据
        if (av_read_frame(input_ctx, pkt) >= 0 && pkt->stream_index == video_stream_index) {
            // 将数据包送入解码器
            if (avcodec_send_packet(decoder_ctx, pkt) == 0) {
                // 不断接收解码后的帧
                while (avcodec_receive_frame(decoder_ctx, frame) == 0) {
                    // 使用 sws 将原始帧转换成 YUV420P 格式帧
                    sws_scale(sws_ctx, (const uint8_t* const*)frame->data, frame->linesize,
                              0, frame->height, yuv_frame->data, yuv_frame->linesize);

                    // yuv_frame->pts = frame_count++;  // 设置显示时间戳
                    // 根据当前是第 frame_count 帧、帧率为 fps，计算该帧在编码器的时间基下的 PTS，赋值给 yuv_frame->pts
                    yuv_frame->pts = av_rescale_q(frame_count++, (AVRational){1, fps}, encoder_ctx->time_base);
                    printf("frame_count=%d, yuv_frame->pts=%lld\n", frame_count, (long long)yuv_frame->pts);
                    
                    // 编码器输入YUV帧
                    
                    if (avcodec_send_frame(encoder_ctx, yuv_frame) == 0) {
                        

                        
                        // 获取编码后的数据包
                        while (avcodec_receive_packet(encoder_ctx, enc_pkt) == 0) {
                            // 打印编码包的时间戳（编码器时间基）
                            printf("编码包编码前 pts=%lld, dts=%lld\n",
                                   (long long)enc_pkt->pts, (long long)enc_pkt->dts);

                            enc_pkt->stream_index = out_stream->index;

                            

                            // 时间戳转换
                            av_packet_rescale_ts(enc_pkt, encoder_ctx->time_base, out_stream->time_base);
                            
                            // 打印编码包时间戳（输出流时间基）
                            printf("编码包编码后 pts=%lld, dts=%lld\n",
                                   (long long)enc_pkt->pts, (long long)enc_pkt->dts);
                            
                            // 写入输出文件
                            av_interleaved_write_frame(out_fmt_ctx, enc_pkt);

                            


                            av_packet_unref(enc_pkt); // 释放编码包
                        }
                        
                    }
                }
            }
            av_packet_unref(pkt); // 释放输入包
        }
    }

    // 写入文件尾
    av_write_trailer(out_fmt_ctx);

    // 释放资源
    av_frame_free(&frame);
    av_frame_free(&yuv_frame);
    av_packet_free(&pkt);
    av_packet_free(&enc_pkt);
}


// 释放所有已申请资源
void free_resources(AVFormatContext* input_ctx, AVFormatContext* out_fmt_ctx,
                    AVCodecContext* decoder_ctx, AVCodecContext* encoder_ctx,
                    struct SwsContext* sws_ctx) {
    avcodec_free_context(&decoder_ctx);
    avcodec_free_context(&encoder_ctx);
    avformat_close_input(&input_ctx);
    avformat_free_context(out_fmt_ctx);
    if (sws_ctx) sws_freeContext(sws_ctx);
}

// 录制主函数，供外部调用，输入参数由 RecorderConfig 配置
int record_video_main(const RecorderConfig* config) {
    
    avdevice_register_all(); // 注册所有输入输出设备

    int video_stream_index = -1;
    // 打开输入设备
    AVFormatContext* input_ctx = open_input_device(config->input_device, &video_stream_index);
    if (!input_ctx) {
        fprintf(stderr, "打开输入设备失败\n");
        return -1;
    }

    // 初始化解码器
    AVCodecContext* decoder_ctx = init_decoder(input_ctx, video_stream_index);
    if (!decoder_ctx) {
        fprintf(stderr, "初始化解码器失败\n");
        avformat_close_input(&input_ctx);
        return -1;
    }

    // 初始化编码器
    AVCodecContext* encoder_ctx = init_encoder(config->width, config->height,
                                               (AVRational){1, config->fps}, (AVRational){config->fps, 1});
    if (!encoder_ctx) {
        fprintf(stderr, "初始化编码器失败\n");
        avcodec_free_context(&decoder_ctx);
        avformat_close_input(&input_ctx);
        return -1;
    }

    // 初始化输出文件
    AVStream* out_stream = NULL;
    AVFormatContext* out_fmt_ctx = init_output_file(config->output_filename, encoder_ctx, &out_stream);
    if (!out_fmt_ctx) {
        fprintf(stderr, "初始化输出文件失败\n");
        avcodec_free_context(&encoder_ctx);
        avcodec_free_context(&decoder_ctx);
        avformat_close_input(&input_ctx);
        return -1;
    }

    // 初始化图像转换器
    struct SwsContext* sws_ctx = init_sws(decoder_ctx, encoder_ctx);
    if (!sws_ctx) {
        fprintf(stderr, "初始化图像转换器失败\n");
        avformat_free_context(out_fmt_ctx);
        avcodec_free_context(&encoder_ctx);
        avcodec_free_context(&decoder_ctx);
        avformat_close_input(&input_ctx);
        return -1;
    }

    // 录制视频主循环
    record_video_loop(config->frame_count, config->fps, input_ctx, video_stream_index,
                      decoder_ctx, encoder_ctx, out_fmt_ctx, out_stream, sws_ctx);

    // 释放所有资源
    free_resources(input_ctx, out_fmt_ctx, decoder_ctx, encoder_ctx, sws_ctx);

    printf("录制完成，已保存为 %s\n", config->output_filename);
    return 0;
}