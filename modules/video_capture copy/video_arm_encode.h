#ifndef VIDEO_ARM_ENCODE_H
#define VIDEO_ARM_ENCODE_H

#include <stdint.h>
#include <linux/videodev2.h>
#include <stddef.h>

#include "video_arm_capture.h"


int init_encoder(int width, int height, const char* filename);
int encode_frame(uint8_t *data, int size, struct Buffer *buffers, struct v4l2_buffer buf, int width, int height);
void close_encoder();

#endif
