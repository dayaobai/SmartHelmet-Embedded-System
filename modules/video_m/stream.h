// stream_shared.h
#ifndef STREAM_H
#define STREAM_H

#include <libavformat/avformat.h>

typedef struct {
    AVFormatContext *fmt_ctx;  // 共享 MP4 的 AVFormatContext
    AVStream        *stream;   // 共享 MP4 的流
    int64_t          start_time;
} RTMPPusherContext;

int rtmp_pusher_init(RTMPPusherContext *ctx, AVFormatContext *fmt_ctx, AVStream *stream, const char *url);
int rtmp_push_h264(RTMPPusherContext *ctx, AVPacket *pkt);
int rtmp_pusher_close(RTMPPusherContext *ctx);

#endif
