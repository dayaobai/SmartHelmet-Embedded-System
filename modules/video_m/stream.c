// stream_.c
#include "stream.h"
#include <stdio.h>
#include <libavutil/time.h>
#include <libavutil/error.h>
#include <unistd.h>

static const char* av_err_str(int errnum)
{
    static char errbuf[128];
    av_strerror(errnum, errbuf, sizeof(errbuf));
    return errbuf;
}

int rtmp_pusher_init(RTMPPusherContext *ctx, AVFormatContext *fmt_ctx, AVStream *stream, const char *url)
{
    if (!ctx || !fmt_ctx || !stream || !url)
        return -1;

    ctx->fmt_ctx = fmt_ctx;
    ctx->stream = stream;

    // 重新打开网络 IO
    if (!(fmt_ctx->oformat->flags & AVFMT_NOFILE)) {
        int ret = avio_open(&fmt_ctx->pb, url, AVIO_FLAG_WRITE);
        if (ret < 0) {
            fprintf(stderr, "avio_open failed: %s\n", av_err_str(ret));
            return -1;
        }
    }

    // 写文件头（SPS/PPS 会自动写入）
    int ret = avformat_write_header(fmt_ctx, NULL);
    if (ret < 0) {
        fprintf(stderr, "avformat_write_header failed: %s\n", av_err_str(ret));
        return -1;
    }

    ctx->start_time = av_gettime();
    printf("RTMP push started: %s\n", url);
    return 0;
}

int rtmp_push_h264(RTMPPusherContext *ctx, AVPacket *pkt)
{
    if (!ctx || !ctx->fmt_ctx || !ctx->stream || !pkt)
        return -1;

    // 使用同一 AVStream，不再转换时间戳
    pkt->stream_index = ctx->stream->index;
    printf("tuituitui");
    // 控制推流速率（可选）
    int64_t now = av_gettime() - ctx->start_time;
    int64_t dts_time = av_rescale_q(pkt->dts, ctx->stream->time_base, (AVRational){1, AV_TIME_BASE});
    if (dts_time > now)
        av_usleep(dts_time - now);

    int ret = av_interleaved_write_frame(ctx->fmt_ctx, pkt);
    if (ret < 0) {
        fprintf(stderr, "av_interleaved_write_frame failed: %s\n", av_err_str(ret));
        return -1;
    }

    return 0;
}

// 关闭 RTMP 推流，但不释放 fmt_ctx
int rtmp_pusher_close(RTMPPusherContext *ctx)
{
    if (!ctx || !ctx->fmt_ctx)
        return 0;

    av_write_trailer(ctx->fmt_ctx);  // 写完 trailer
    // 不再调用 avio_closep
    ctx->stream  = NULL;
    printf("RTMP push stopped\n");
    return 0;
}