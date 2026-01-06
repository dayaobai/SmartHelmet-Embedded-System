#include "video_arm_encode.h"

#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>


AVFormatContext* fmt_ctx = NULL;
AVCodecContext* codec_ctx = NULL;
AVStream* video_st = NULL;
AVFrame* frame_nv12 = NULL;
AVFrame* frame_yuv420p = NULL;


struct SwsContext* sws_ctx = NULL;
//AVPacket pkt;
AVPacket *pkt = NULL;

int frame_index = 0;


int init_encoder(int width, int height, const char* filename) {
    avformat_alloc_output_context2(&fmt_ctx, NULL, NULL, filename);
    if (!fmt_ctx){
        fprintf(stderr, "创建输出上下文失败\n");
        return -1;
    }

    // 使用软件编码器 x264
    const AVCodec* codec = avcodec_find_encoder_by_name("libx264");
    if (!codec) {
        fprintf(stderr, "找不到 H264 编码器\n");
        avformat_free_context(fmt_ctx);
        return -1;
    }

    video_st = avformat_new_stream(fmt_ctx, NULL);
    if (!video_st){
        fprintf(stderr, "创建输出流失败\n");
        avformat_free_context(fmt_ctx);
        return -1;
    }

    codec_ctx = avcodec_alloc_context3(codec);
    codec_ctx->codec_id = AV_CODEC_ID_H264;
    codec_ctx->width = width;
    codec_ctx->height = height;
    codec_ctx->time_base = (AVRational){1, 25};
    codec_ctx->framerate = (AVRational){25, 1};
    codec_ctx->pix_fmt = AV_PIX_FMT_YUV420P;
    codec_ctx->codec_type = AVMEDIA_TYPE_VIDEO;
    codec_ctx->gop_size = 10;
    codec_ctx->max_b_frames = 0;

    AVDictionary* opts = NULL;
    av_dict_set(&opts, "preset", "ultrafast", 0);

    if (avcodec_open2(codec_ctx, codec, &opts) < 0) {
        fprintf(stderr, "打开编码器失败\n");
        av_dict_free(&opts);
        avcodec_free_context(&codec_ctx);
        avformat_free_context(fmt_ctx);
        return -1;
    }
    av_dict_free(&opts);


    if (avcodec_parameters_from_context(video_st->codecpar, codec_ctx) < 0) {
        fprintf(stderr, "复制编码参数失败\n");
        avcodec_free_context(&codec_ctx);
        avformat_free_context(fmt_ctx);
        return -1;
    }
    
    

    if (!(fmt_ctx->oformat->flags & AVFMT_NOFILE)) {
        if (avio_open(&fmt_ctx->pb, filename, AVIO_FLAG_WRITE) < 0) {
            fprintf(stderr, "打开输出文件失败\n");
            avcodec_free_context(&codec_ctx);
            avformat_free_context(fmt_ctx);
            return -1;
        }
    }

    if (avformat_write_header(fmt_ctx, NULL) < 0) {
        fprintf(stderr, "写入文件头失败\n");
        avcodec_free_context(&codec_ctx);
        avformat_free_context(fmt_ctx);
        return -1;
    }

    // 分配 NV12 格式的输入帧，用于填充采集数据
    frame_nv12 = av_frame_alloc();
    //frame->format = codec_ctx->pix_fmt;
    frame_nv12->format = AV_PIX_FMT_NV12;
    frame_nv12->width  = codec_ctx->width;
    frame_nv12->height = codec_ctx->height;
    if (av_frame_get_buffer(frame_nv12, 32) < 0) {
        fprintf(stderr, "分配 NV12 AVFrame 缓冲失败\n");
        av_frame_free(&frame_nv12);
        avcodec_free_context(&codec_ctx);
        avformat_free_context(fmt_ctx);
        return -1;
    }

    // 分配 YUV420P 格式的转换后帧，传给编码器
    frame_yuv420p = av_frame_alloc();
    frame_yuv420p->format = AV_PIX_FMT_YUV420P;
    frame_yuv420p->width = width;
    frame_yuv420p->height = height;
    if (av_frame_get_buffer(frame_yuv420p, 32) < 0) {
        fprintf(stderr, "分配 YUV420P AVFrame 缓冲失败\n");
        av_frame_free(&frame_nv12);
        av_frame_free(&frame_yuv420p);
        avcodec_free_context(&codec_ctx);
        avformat_free_context(fmt_ctx);
        return -1;
    }


    // 初始化格式转换上下文
    sws_ctx = sws_getContext(
        width, height, AV_PIX_FMT_NV12,
        width, height, AV_PIX_FMT_YUV420P,
        SWS_FAST_BILINEAR, NULL, NULL, NULL);

    if (!sws_ctx) {
        fprintf(stderr, "创建格式转换上下文失败\n");
        av_frame_free(&frame_nv12);
        av_frame_free(&frame_yuv420p);
        avcodec_free_context(&codec_ctx);
        avformat_free_context(fmt_ctx);
        return -1;
    }


    pkt = av_packet_alloc();
    if (!pkt) {
        fprintf(stderr, "分配 AVPacket 失败\n");
        // 处理错误
    }

    return 0;
}
int encode_frame(uint8_t* data, int size, struct Buffer* buffers, struct v4l2_buffer buf, int width, int height) {

    // 2. 把摄像头原始帧拷贝到 FFmpeg 输入帧中

    // 采集缓冲区 NV12 数据拷贝到 frame_nv12
    // 注意：这里不能直接赋值指针，否则 frame_nv12 内存管理会出问题，拷贝数据
    memcpy(frame_nv12->data[0], buffers[buf.index].start, width * height);         // Y平面
    memcpy(frame_nv12->data[1], buffers[buf.index].start + width * height, width * height / 2); // UV平面

    // frame_nv12->linesize[0] = width;
    // frame_nv12->linesize[1] = width;
    
    // 3. 转换图像格式（NV12 → YUV420P）
    sws_scale(sws_ctx,
        (const uint8_t* const*)frame_nv12->data,
        frame_nv12->linesize,
        0,
        height,
        frame_yuv420p->data,
        frame_yuv420p->linesize);
        
    frame_yuv420p->pts = frame_index++;

    // 4. 编码成 H.264
    // AVPacket pkt;
    // av_init_packet(pkt);
    av_packet_alloc();
    pkt->data = NULL;
    pkt->size = 0;

    int ret = avcodec_send_frame(codec_ctx, frame_yuv420p);
    if (ret < 0) {
        fprintf(stderr, "发送帧到编码器失败\n");
    }


    while (ret >= 0) {
        ret = avcodec_receive_packet(codec_ctx, pkt);
        if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF)
            break;
        else if (ret < 0) {
            fprintf(stderr, "编码失败\n");
            break;
        }

        pkt->stream_index = video_st->index;
        av_packet_rescale_ts(pkt, codec_ctx->time_base, video_st->time_base);
        // 写入 MP4 文件
        if (av_interleaved_write_frame(fmt_ctx, pkt) < 0) {
            fprintf(stderr, "写入数据包失败\n");
            av_packet_unref(pkt);
            break;
        }
        av_packet_unref(pkt);
    }

    // // 5.把用完的缓冲区还回驱动（让驱动继续采集）
    // if (xioctl(fd, VIDIOC_QBUF, &buf) < 0) {
    //     perror("入队缓冲区失败");
    // }

    return 0;
}

void close_encoder() {
    avcodec_send_frame(codec_ctx, NULL); // flush
    while (avcodec_receive_packet(codec_ctx, pkt) == 0) {
        pkt->stream_index = video_st->index;
        av_interleaved_write_frame(fmt_ctx, pkt);
        av_packet_unref(pkt);
    }

    av_write_trailer(fmt_ctx);
    

    if (pkt) {
        av_packet_free(&pkt);
        pkt = NULL;
    }
    if (frame_nv12) av_frame_free(&frame_nv12);
    if (frame_yuv420p) av_frame_free(&frame_yuv420p);
    if (sws_ctx) sws_freeContext(sws_ctx);
    if (codec_ctx) avcodec_free_context(&codec_ctx);
    if (fmt_ctx) {
        if (!(fmt_ctx->oformat->flags & AVFMT_NOFILE))
            avio_closep(&fmt_ctx->pb);
        avformat_free_context(fmt_ctx);
        fmt_ctx = NULL;
    }
}
