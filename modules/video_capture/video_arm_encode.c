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

    // MJPEG 解码器
    const AVCodec *jpeg_codec = avcodec_find_decoder(AV_CODEC_ID_MJPEG);
    AVCodecContext *jpeg_ctx = avcodec_alloc_context3(jpeg_codec);
    avcodec_open2(jpeg_ctx, jpeg_codec, NULL);

    struct SwsContext *sws_ctx = sws_getContext(WIDTH, HEIGHT, AV_PIX_FMT_YUVJ422P,
                                                WIDTH, HEIGHT, AV_PIX_FMT_YUV420P,
                                                SWS_BICUBIC, NULL, NULL, NULL);

    return 0;
}
int encode_frame(uint8_t* data, int size, struct Buffer* buffers, struct v4l2_buffer buf, int width, int height) {

    // 2. 把摄像头原始帧拷贝到 FFmpeg 输入帧中

    // // 采集缓冲区 NV12 数据拷贝到 frame_nv12
    // // 注意：这里不能直接赋值指针，否则 frame_nv12 内存管理会出问题，拷贝数据
    // memcpy(frame_nv12->data[0], buffers[buf.index].start, width * height);         // Y平面
    // memcpy(frame_nv12->data[1], buffers[buf.index].start + width * height, width * height / 2); // UV平面

    // // frame_nv12->linesize[0] = width;
    // // frame_nv12->linesize[1] = width;
    
    // // 3. 转换图像格式（NV12 → YUV420P）
    // sws_scale(sws_ctx,
    //     (const uint8_t* const*)frame_nv12->data,
    //     frame_nv12->linesize,
    //     0,
    //     height,
    //     frame_yuv420p->data,
    //     frame_yuv420p->linesize);
        
    // frame_yuv420p->pts = frame_index++;

    // 构造 MJPEG AVPacket
    AVPacket pkt;
    av_init_packet(&pkt);
    pkt.data = buffers[buf.index].start;
    pkt.size = buf.bytesused;



    // 解码 MJPEG
    AVFrame *frame = av_frame_alloc();

    int ret = avcodec_send_packet(jpeg_ctx, &pkt);
    if (ret >= 0) {
        ret = avcodec_receive_frame(jpeg_ctx, frame);
        if (ret >= 0) {
            // 转换到 YUV420P
            AVFrame *yuv420p = av_frame_alloc();
            yuv420p->format = AV_PIX_FMT_YUV420P;
            yuv420p->width = WIDTH;
            yuv420p->height = HEIGHT;
            av_frame_get_buffer(yuv420p, 32);

            sws_scale(sws_ctx,
                        (const uint8_t * const*)frame->data, frame->linesize,
                        0, HEIGHT,
                        yuv420p->data, yuv420p->linesize);

            // 编码为 H.264
            avcodec_send_frame(c, yuv420p);
            AVPacket enc_pkt;
            av_init_packet(&enc_pkt);
            enc_pkt.data = NULL;
            enc_pkt.size = 0;
            while (avcodec_receive_packet(c, &enc_pkt) == 0) {
                av_interleaved_write_frame(out_ctx, &enc_pkt);
                av_packet_unref(&enc_pkt);
            }
            av_frame_free(&yuv420p);
        }
    }
    av_frame_free(&frame);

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
