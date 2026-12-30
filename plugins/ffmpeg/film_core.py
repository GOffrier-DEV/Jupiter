# film.c = ffplay's own functions, taken from fftools/ffplay.c, between our head and tail; the few places that change are the cut() below. film_core.py ffplay.c film_head.c film_tail.c film.c
import re, sys
s = open(sys.argv[1], encoding='utf-8').read(); out = [open(sys.argv[2], encoding='utf-8').read()]
def struct(a, b): i = s.index(a); return s[i:s.index(b, i) + len(b)] + '\n'
def fun(n):
    m = re.search(r'^(?:static |int )[^;{=]*\b%s\([^;{]*\)\s*\{' % n, s, re.M); assert m, n; return s[m.start():s.index('\n}\n', m.start()) + 3] + '\n'
types = struct('typedef struct MyAVPacketList', '} VideoState;'); 
def cut(t, a, b=''): assert a in t, a; return t.replace(a, b)
types = cut(types, '#define VIDEO_PICTURE_QUEUE_SIZE 3', '#define VIDEO_PICTURE_QUEUE_SIZE FILM_MOST')
for l in ('    AVTXContext *rdft;\n', '    av_tx_fn rdft_fn;\n', '    AVComplexFloat *rdft_data;\n', '    RenderParams render_params;\n', '    SDL_Texture *vis_texture;\n', '    SDL_Texture *sub_texture;\n', '    SDL_Texture *vid_texture;\n', '    struct SwsContext *sub_convert_ctx;\n'): types = cut(types, l)
types = cut(types, '    int64_t pkt_pos;\n} FrameData;', '    int64_t pkt_pos, pts, dts;\n} FrameData;')      # for film_time
types = re.sub(r'    AVFilter(Context|Graph) \*[^\n]*\n', '', types); out.append(types)
out.append(open(sys.argv[2].replace('head', 'options'), encoding='utf-8').read())
for n in '''packet_queue_put_private packet_queue_put packet_queue_put_nullpacket packet_queue_init packet_queue_flush packet_queue_destroy packet_queue_abort packet_queue_start packet_queue_get
decoder_init decoder_decode_frame decoder_destroy frame_queue_unref_item frame_queue_init frame_queue_destroy frame_queue_signal frame_queue_peek frame_queue_peek_next frame_queue_peek_last frame_queue_peek_writable
frame_queue_peek_readable frame_queue_push frame_queue_next frame_queue_nb_remaining decoder_abort get_clock set_clock_at set_clock set_clock_speed init_clock sync_clock_to_slave get_master_sync_type get_master_clock
stream_seek stream_toggle_pause toggle_pause step_to_next_frame compute_target_delay vp_duration update_video_pts queue_picture get_video_frame synchronize_audio audio_decode_frame
sdl_audio_callback decoder_start stream_has_enough_packets decode_interrupt_cb'''.split():
    f = fun(n)
    if n == 'decoder_decode_frame': f = cut(f, 'frame->pts = frame->best_effort_timestamp;', 'frame->pts = film_time(d, frame);'); f = cut(f, 'fd->pkt_pos = d->pkt->pos;', 'fd->pkt_pos = d->pkt->pos; film_packet(d, fd);')
    if n == 'queue_picture': f = cut(f, '    set_default_window_size(vp->width, vp->height, vp->sar);\n')
    if n == 'sdl_audio_callback':
        f = cut(f, "               if (is->show_mode != SHOW_MODE_VIDEO)\n                   update_sample_display(is, (int16_t *)is->audio_buf, audio_size);\n")
        f = cut(f, '                SDL_MixAudioFormat(stream, (uint8_t *)is->audio_buf + is->audio_buf_index, AUDIO_S16SYS, len1, is->audio_volume);', '                mix((int16_t *)stream, (const int16_t *)(is->audio_buf + is->audio_buf_index), len1 / 2, is->audio_volume);')
        f = cut(f, 'if (audio_size < 0) {', 'if (audio_size < 0) {\n                if (!is->paused && !is->eof) film_silent++;')
        f = cut(f, 'is->audio_buf_size = audio_size;', 'is->audio_buf_size = audio_size; if (film_changed) { film_gap = av_gettime_relative() / 1e6 - film_changed; film_changed = 0; }')
    if n == 'sdl_audio_callback':
        f = cut(f, '    if (!isnan(is->audio_clock)) {', '''    if (!is->audio_buf && sound_over(is)) set_clock(&is->audclk, get_clock(&is->audclk), is->audclk.serial);      /* the sound is over before the picture: its clock goes on. Standing still, as ffplay leaves it, it would hold every picture for twice its time. Set to what it shows at this moment, so that a pause holds it here; not to audio_callback_time, which is up to half a buffer ago */
    else if (!isnan(is->audio_clock)) {''')
    if n == 'get_video_frame': f = cut(f, '                    is->videoq.nb_packets) {', '                    is->videoq.nb_packets && !film_soft && film_inRow++ < 3) {                /* ffplay drops without end when the decoder is too slow: then the screen stands still. Large H.264 is always late: what is decoded is shown */'); f = cut(f, '    return got_picture;', '    if (got_picture) film_inRow = 0;\n    return got_picture;')
    if n == 'sdl_audio_callback': f = 'static int sound_over(VideoState* is) { return !is->audioq.nb_packets && (is->eof || is->videoq.nb_packets > 25); }      /* no more sound here, though the file is read far beyond */\n' + f
    if n == 'audio_decode_frame': f = cut(f, '#if defined(_WIN32)', '#if 1                                   /* as on Windows: never wait for ever inside the sound thread */')
    if n == 'audio_decode_frame': f = cut(f, 'if (ret < 0 || swr_init(is->swr_ctx) < 0) {', 'studio(is->swr_ctx, af->frame, is->audio_tgt.ch_layout.nb_channels);\n        if (ret < 0 || swr_init(is->swr_ctx) < 0) {')
    if n == 'stream_has_enough_packets': f = cut(f, 'queue->duration > 1.0', 'queue->duration > READ_AHEAD')
    if n == 'packet_queue_flush': f = cut(f, '        av_packet_free(&pkt1.pkt);', '        av_packet_free(&pkt1.pkt), breathe(&busySince);')
    out.append(f)
out.append(open(sys.argv[3], encoding='utf-8').read()); open(sys.argv[4], 'w', encoding='utf-8', newline='\n').write('\n'.join(out))
