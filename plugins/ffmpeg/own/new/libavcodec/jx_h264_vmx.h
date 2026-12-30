/* H.264 with the vector unit, where the CPU makes the pictures: jx_h264_vmx.c. Called at the end of FFmpeg's own functions that fill these tables */
#ifndef AVCODEC_JX_H264_VMX_H
#define AVCODEC_JX_H264_VMX_H
struct H264QpelContext; struct H264ChromaContext; struct H264DSPContext;
extern int jx_h264_vmx;
void jx_h264qpel_vmx(struct H264QpelContext *c, int depth);
void jx_h264chroma_vmx(struct H264ChromaContext *c, int depth);
void jx_h264dsp_vmx(struct H264DSPContext *c, int depth, int chroma);
void jx_vmx_keep(unsigned char *p);              /* 96 bytes on a multiple of 16 */
void jx_vmx_back(const unsigned char *p);
#endif
