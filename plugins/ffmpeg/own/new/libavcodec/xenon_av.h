#ifndef AVCODEC_XENON_AV_H
#define AVCODEC_XENON_AV_H
#include "avcodec.h"
int ff_xenon_open(AVCodecContext *c); void ff_xenon_opened(AVCodecContext *c); void ff_xenon_closed(AVCodecContext *c); int ff_xenon_mine(const AVCodecContext *c);
void ff_xenon_packet(AVCodecContext *c, const AVPacket *p); void ff_xenon_frame(AVCodecContext *c, AVFrame *f); void ff_xenon_ended(AVCodecContext *c); void ff_xenon_flush(AVCodecContext *c); void ff_xenon_waiting(AVCodecContext *c, int on); void ff_xenon_out(void); void ff_xenon_back(void);
#endif
