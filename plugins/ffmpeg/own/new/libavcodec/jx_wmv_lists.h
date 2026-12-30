#ifndef JX_WMV_LISTS_H
#define JX_WMV_LISTS_H
#include "jx_wmv_pipe.h"
typedef struct JxWmvListCount { int blocks, luma, chroma, draws, bytes, filter[8]; } JxWmvListCount; extern JxWmvListCount ff_jx_lists_count;     /* filter: luma, chroma for horizontal 8 grid, middle, vertical 8 grid, middle */
int ff_jx_lists(const JxWmvJob *j, int copy);                                  /* copy: sort the coefficient blocks by type and turn them to the shader's order */
extern unsigned long long jx_wmv_list_time[2][3]; extern int jx_wmv_list_pictures[3], jx_wmv_list_bytes[3];
#endif
