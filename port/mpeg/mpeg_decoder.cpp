// Movie decoder library (see mpg_api.h): FFmpeg's MPEG-2 parser splits the elementary stream
// into pictures, its decoder returns them in display order.
#include "mpg_api.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/frame.h>
}

#include <algorithm>
#include <deque>
#include <new>
#include <vector>

namespace {

struct Decoder {
    const AVCodec* codec = nullptr;
    AVCodecContext* ctx = nullptr;
    AVCodecParserContext* parser = nullptr;
    AVPacket* pkt = nullptr;
    AVFrame* frame = nullptr;
    std::deque<std::vector<uint8_t>> waiting; // pictures the decoder refused until one is received
    bool flush_waiting = false; // the end-of-stream packet is among them
    bool ended = false;
    bool drained = false;
};

bool open(Decoder& d)
{
    d.ctx = avcodec_alloc_context3(d.codec);
    d.parser = av_parser_init(AV_CODEC_ID_MPEG2VIDEO);
    if (!d.ctx || !d.parser) {
        return false;
    }
    d.ctx->thread_count = 1;
    return avcodec_open2(d.ctx, d.codec, nullptr) == 0;
}

void close(Decoder& d)
{
    if (d.parser) {
        av_parser_close(d.parser);
        d.parser = nullptr;
    }
    avcodec_free_context(&d.ctx);
}

int send_now(Decoder& d, const uint8_t* data, int size)
{
    d.pkt->data = const_cast<uint8_t*>(data);
    d.pkt->size = size;
    return avcodec_send_packet(d.ctx, size ? d.pkt : nullptr);
}

// Sends what waits, in order, until the decoder wants a picture received first.
void send_waiting(Decoder& d)
{
    while (!d.waiting.empty()) {
        std::vector<uint8_t>& p = d.waiting.front();
        if (send_now(d, p.data(), static_cast<int>(p.size() - AV_INPUT_BUFFER_PADDING_SIZE)) == AVERROR(EAGAIN)) {
            return;
        }
        d.waiting.pop_front();
    }
    if (d.flush_waiting && send_now(d, nullptr, 0) != AVERROR(EAGAIN)) {
        d.flush_waiting = false;
    }
}

// One picture's packet (size 0: end of stream). Kept when the decoder isn't ready for it.
void decode_packet(Decoder& d, const uint8_t* data, int size)
{
    send_waiting(d);
    if (size == 0) {
        d.flush_waiting = true;
        send_waiting(d);
        return;
    }
    if (d.waiting.empty() && !d.flush_waiting && send_now(d, data, size) != AVERROR(EAGAIN)) {
        return; // sent, or an invalid picture the decoder skips
    }
    // Kept with the zeroed padding FFmpeg's decoders may read past a packet's end (the parser's
    // own buffer has it; a copy needs it too).
    std::vector<uint8_t>& kept = d.waiting.emplace_back(data, data + size);
    kept.resize(static_cast<size_t>(size) + AV_INPUT_BUFFER_PADDING_SIZE, 0);
}

} // namespace

extern "C" {

int mpg_api_version(void)
{
    return MPG_API_VERSION;
}

void* mpg_create(void)
{
    auto* d = new (std::nothrow) Decoder;
    if (!d) {
        return nullptr;
    }
    d->codec = avcodec_find_decoder(AV_CODEC_ID_MPEG2VIDEO);
    d->pkt = av_packet_alloc();
    d->frame = av_frame_alloc();
    if (!d->codec || !d->pkt || !d->frame || !open(*d)) {
        mpg_destroy(d);
        return nullptr;
    }
    return d;
}

void mpg_destroy(void* dec)
{
    auto* d = static_cast<Decoder*>(dec);
    if (!d) {
        return;
    }
    close(*d);
    av_packet_free(&d->pkt);
    av_frame_free(&d->frame);
    delete d;
}

void mpg_reset(void* dec)
{
    auto* d = static_cast<Decoder*>(dec);
    close(*d);
    open(*d);
    d->waiting.clear();
    d->flush_waiting = false;
    d->ended = false;
    d->drained = false;
}

int mpg_send(void* dec, const uint8_t* data, size_t len)
{
    auto* d = static_cast<Decoder*>(dec);
    while (len > 0) {
        uint8_t* out = nullptr;
        int out_size = 0;
        int used = av_parser_parse2(d->parser, d->ctx, &out, &out_size, data, static_cast<int>(len), AV_NOPTS_VALUE, AV_NOPTS_VALUE, 0);
        if (used < 0) {
            return used;
        }
        data += used;
        len -= static_cast<size_t>(used);
        if (out_size > 0) {
            decode_packet(*d, out, out_size);
        }
    }
    return 0;
}

void mpg_end(void* dec)
{
    auto* d = static_cast<Decoder*>(dec);
    if (d->ended) {
        return;
    }
    d->ended = true;
    // The parser holds the last picture until it sees the next start code.
    uint8_t* out = nullptr;
    int out_size = 0;
    av_parser_parse2(d->parser, d->ctx, &out, &out_size, nullptr, 0, AV_NOPTS_VALUE, AV_NOPTS_VALUE, 0);
    if (out_size > 0) {
        decode_packet(*d, out, out_size);
    }
    decode_packet(*d, nullptr, 0); // enter draining
}

int mpg_receive(void* dec, MpgFrame* f)
{
    auto* d = static_cast<Decoder*>(dec);
    if (d->drained) {
        return -1;
    }
    send_waiting(*d);
    int r = avcodec_receive_frame(d->ctx, d->frame);
    if (r == AVERROR(EAGAIN)) {
        return 0;
    }
    if (r == AVERROR_EOF || r < 0) {
        if (d->ended) {
            d->drained = true;
            return -1;
        }
        return 0;
    }
    f->width = d->frame->width;
    f->height = d->frame->height;
    for (int i = 0; i < 3; i++) {
        f->plane[i] = d->frame->data[i];
        f->stride[i] = d->frame->linesize[i];
    }
    f->picture_type = d->frame->pict_type == AV_PICTURE_TYPE_I ? 1 : d->frame->pict_type == AV_PICTURE_TYPE_P ? 2 : 3;
    return 1;
}

} // extern "C"

// ---- Movie files (the asset overlay's) and the disc's movies written as Matroska ----

#ifdef IMOQ_MPEG_PLAYER
extern "C" {
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>
#include <libavutil/pixdesc.h>
#include <libswresample/swresample.h>
}
#include <cstdio>
#include <cstring>
#include <string>
#endif

namespace {

void set_err(char* err, int len, const std::string& s)
{
    if (err && len > 0) {
        std::snprintf(err, static_cast<size_t>(len), "%s", s.c_str());
    }
}

#ifdef IMOQ_MPEG_PLAYER
std::string av_err(int r)
{
    char buf[AV_ERROR_MAX_STRING_SIZE] = {};
    av_strerror(r, buf, sizeof(buf));
    return buf;
}

struct Movie {
    AVFormatContext* fmt = nullptr;
    int vs = -1, as = -1;
    AVCodecContext* vctx = nullptr;
    AVCodecContext* actx = nullptr;
    SwrContext* swr = nullptr;
    AVPacket* pkt = nullptr;
    AVFrame* frame = nullptr;
    bool flushed = false, v_done = false, a_done = false;
    std::vector<int16_t> audio;
    std::vector<uint8_t> planes[3]; // a picture brought to 8 bits
};

void close_movie(Movie* m)
{
    avcodec_free_context(&m->vctx);
    avcodec_free_context(&m->actx);
    swr_free(&m->swr);
    av_packet_free(&m->pkt);
    av_frame_free(&m->frame);
    if (m->fmt) {
        avformat_close_input(&m->fmt);
    }
    delete m;
}

AVCodecContext* open_decoder(AVStream* st, bool video, std::string* why)
{
    const AVCodec* codec = avcodec_find_decoder(st->codecpar->codec_id);
    if (!codec) {
        *why = std::string("no decoder for ") + avcodec_get_name(st->codecpar->codec_id) + " in this build";
        return nullptr;
    }
    AVCodecContext* c = avcodec_alloc_context3(codec);
    avcodec_parameters_to_context(c, st->codecpar);
    c->pkt_timebase = st->time_base;
    if (video) {
        c->thread_count = 0; // (as many as there are cores: HD replacements)
    }
    int r = avcodec_open2(c, codec, nullptr);
    if (r < 0) {
        *why = std::string("can't open the ") + codec->name + " decoder: " + av_err(r);
        avcodec_free_context(&c);
    }
    return c;
}

// The picture as 8-bit 4:2:0 planes: as decoded, or 10-bit brought down.
bool picture(Movie* m, AVFrame* f, MpgFrame* out)
{
    out->width = f->width;
    out->height = f->height;
    out->picture_type = f->pict_type == AV_PICTURE_TYPE_I ? 1 : f->pict_type == AV_PICTURE_TYPE_P ? 2 : 3;
    if (f->format == AV_PIX_FMT_YUV420P || f->format == AV_PIX_FMT_YUVJ420P) {
        for (int i = 0; i < 3; i++) {
            out->plane[i] = f->data[i];
            out->stride[i] = f->linesize[i];
        }
        return true;
    }
    if (f->format == AV_PIX_FMT_YUV420P10LE) {
        for (int i = 0; i < 3; i++) {
            int w = i ? (f->width + 1) / 2 : f->width;
            int h = i ? (f->height + 1) / 2 : f->height;
            m->planes[i].resize(static_cast<size_t>(w) * h);
            for (int y = 0; y < h; y++) {
                const uint16_t* src = reinterpret_cast<const uint16_t*>(f->data[i] + static_cast<size_t>(y) * f->linesize[i]);
                uint8_t* dst = &m->planes[i][static_cast<size_t>(y) * w];
                for (int x = 0; x < w; x++) {
                    dst[x] = static_cast<uint8_t>(src[x] >> 2);
                }
            }
            out->plane[i] = m->planes[i].data();
            out->stride[i] = w;
        }
        return true;
    }
    return false;
}
#endif

} // namespace

extern "C" {

void* mpg_open(const char* path, MpgInfo* info, char* err, int err_len)
{
#ifdef IMOQ_MPEG_PLAYER
    auto* m = new (std::nothrow) Movie;
    if (!m) {
        return nullptr;
    }
    std::string why;
    int r = avformat_open_input(&m->fmt, path, nullptr, nullptr);
    if (r < 0) {
        set_err(err, err_len, "can't open it: " + av_err(r));
        m->fmt = nullptr;
        close_movie(m);
        return nullptr;
    }
    if ((r = avformat_find_stream_info(m->fmt, nullptr)) < 0) {
        set_err(err, err_len, "can't read its streams: " + av_err(r));
        close_movie(m);
        return nullptr;
    }
    m->vs = av_find_best_stream(m->fmt, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    m->as = av_find_best_stream(m->fmt, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    if (m->vs < 0) {
        set_err(err, err_len, "it has no video");
        close_movie(m);
        return nullptr;
    }
    AVStream* vst = m->fmt->streams[m->vs];
    int pf = vst->codecpar->format;
    if (pf != AV_PIX_FMT_YUV420P && pf != AV_PIX_FMT_YUVJ420P && pf != AV_PIX_FMT_YUV420P10LE) {
        const char* name = av_get_pix_fmt_name(static_cast<AVPixelFormat>(pf));
        set_err(err, err_len, std::string("its pixel format is ") + (name ? name : "unknown") + " (yuv420p or yuv420p10le play)");
        close_movie(m);
        return nullptr;
    }
    if (!(m->vctx = open_decoder(vst, true, &why))) {
        set_err(err, err_len, why);
        close_movie(m);
        return nullptr;
    }
    if (m->as >= 0) {
        AVStream* ast = m->fmt->streams[m->as];
        if ((m->actx = open_decoder(ast, false, &why))) {
            AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO;
            if (swr_alloc_set_opts2(&m->swr, &stereo, AV_SAMPLE_FMT_S16, 48000, &m->actx->ch_layout, m->actx->sample_fmt,
                    m->actx->sample_rate, 0, nullptr) < 0 || swr_init(m->swr) < 0) {
                swr_free(&m->swr);
                avcodec_free_context(&m->actx);
            }
        }
        if (!m->actx) {
            m->as = -1; // (the picture plays without it)
        }
    }
    m->pkt = av_packet_alloc();
    m->frame = av_frame_alloc();
    if (info) {
        info->width = vst->codecpar->width;
        info->height = vst->codecpar->height;
        AVRational fr = vst->avg_frame_rate.num ? vst->avg_frame_rate : vst->r_frame_rate;
        info->fps = fr.num && fr.den ? av_q2d(fr) : 0.0;
        AVRational sar = av_guess_sample_aspect_ratio(m->fmt, vst, nullptr);
        double s = sar.num && sar.den ? av_q2d(sar) : 1.0;
        info->aspect = info->height ? info->width * s / info->height : 4.0 / 3.0;
        info->has_audio = m->as >= 0;
        info->duration = m->fmt->duration > 0 ? static_cast<double>(m->fmt->duration) / AV_TIME_BASE : 0.0;
    }
    return m;
#else
    (void)path;
    (void)info;
    set_err(err, err_len, "this imoq_mpeg build reads no movie files (tools/build_ffmpeg.sh)");
    return nullptr;
#endif
}

int mpg_next(void* movie, MpgEvent* ev)
{
#ifdef IMOQ_MPEG_PLAYER
    auto* m = static_cast<Movie*>(movie);
    for (;;) {
        if (!m->v_done) {
            int r = avcodec_receive_frame(m->vctx, m->frame);
            if (r == 0) {
                AVStream* st = m->fmt->streams[m->vs];
                int64_t t = m->frame->best_effort_timestamp;
                ev->kind = 1;
                ev->pts = t == AV_NOPTS_VALUE ? -1.0 : t * av_q2d(st->time_base);
                bool ok = picture(m, m->frame, &ev->video);
                av_frame_unref(m->frame);
                if (ok) {
                    return 1;
                }
                continue;
            }
            if (r == AVERROR_EOF) {
                m->v_done = true;
            }
        }
        if (m->actx && !m->a_done) {
            int r = avcodec_receive_frame(m->actx, m->frame);
            if (r == 0) {
                AVStream* st = m->fmt->streams[m->as];
                int64_t t = m->frame->best_effort_timestamp;
                int out = swr_get_out_samples(m->swr, m->frame->nb_samples);
                m->audio.resize(static_cast<size_t>(out) * 2 + 64);
                uint8_t* dst = reinterpret_cast<uint8_t*>(m->audio.data());
                int n = swr_convert(m->swr, &dst, out, const_cast<const uint8_t**>(m->frame->extended_data), m->frame->nb_samples);
                av_frame_unref(m->frame);
                if (n > 0) {
                    ev->kind = 2;
                    ev->pts = t == AV_NOPTS_VALUE ? -1.0 : t * av_q2d(st->time_base);
                    ev->audio = m->audio.data();
                    ev->audio_frames = n;
                    return 1;
                }
                continue;
            }
            if (r == AVERROR_EOF) {
                m->a_done = true;
            }
        }
        else {
            m->a_done = true;
        }
        if (m->v_done && m->a_done) {
            return 0;
        }
        if (m->flushed) {
            continue; // (draining: the decoders give what they hold, then EOF)
        }
        int r = av_read_frame(m->fmt, m->pkt);
        if (r < 0) {
            m->flushed = true;
            avcodec_send_packet(m->vctx, nullptr);
            if (m->actx) {
                avcodec_send_packet(m->actx, nullptr);
            }
            continue;
        }
        if (m->pkt->stream_index == m->vs) {
            avcodec_send_packet(m->vctx, m->pkt); // (EAGAIN can't happen: every picture is received first)
        }
        else if (m->pkt->stream_index == m->as) {
            avcodec_send_packet(m->actx, m->pkt);
        }
        av_packet_unref(m->pkt);
    }
#else
    (void)movie;
    (void)ev;
    return -1;
#endif
}

void mpg_close(void* movie)
{
#ifdef IMOQ_MPEG_PLAYER
    if (movie) {
        close_movie(static_cast<Movie*>(movie));
    }
#else
    (void)movie;
#endif
}

#ifdef IMOQ_MPEG_PLAYER
namespace {
struct MemReader {
    const uint8_t* data;
    size_t len, pos;
};

int mem_read(void* opaque, uint8_t* buf, int size)
{
    auto* r = static_cast<MemReader*>(opaque);
    size_t n = std::min(static_cast<size_t>(size), r->len - r->pos);
    if (n == 0) {
        return AVERROR_EOF;
    }
    std::memcpy(buf, r->data + r->pos, n);
    r->pos += n;
    return static_cast<int>(n);
}

int64_t mem_seek(void* opaque, int64_t offset, int whence)
{
    auto* r = static_cast<MemReader*>(opaque);
    if (whence == AVSEEK_SIZE) {
        return static_cast<int64_t>(r->len);
    }
    int64_t base = whence == SEEK_CUR ? static_cast<int64_t>(r->pos) : whence == SEEK_END ? static_cast<int64_t>(r->len) : 0;
    int64_t to = base + offset;
    if (to < 0 || to > static_cast<int64_t>(r->len)) {
        return -1;
    }
    r->pos = static_cast<size_t>(to);
    return to;
}
} // namespace
#endif

int mpg_write_movie(const char* path, const uint8_t* video, size_t video_len, const int16_t* pcm, size_t pcm_frames, int rate,
    int channels, char* err, int err_len)
{
#ifdef IMOQ_MPEG_PLAYER
    // The video read back as an elementary stream, the way the ffmpeg tool reads a .m2v (its
    // timestamps made from the pictures' order and the sequence header's rate), copied as it is.
    MemReader mem { video, video_len, 0 };
    AVFormatContext* in = avformat_alloc_context();
    auto* iobuf = static_cast<uint8_t*>(av_malloc(64 * 1024));
    in->pb = avio_alloc_context(iobuf, 64 * 1024, 0, &mem, mem_read, nullptr, mem_seek);
    AVFormatContext* out = nullptr;
    AVPacket* pkt = av_packet_alloc();
    int r = 0;
    std::string why;
    auto done = [&](int code) {
        if (out) {
            if (out->pb) {
                avio_closep(&out->pb);
            }
            avformat_free_context(out);
        }
        if (in) {
            AVIOContext* pb = in->pb;
            avformat_close_input(&in);
            if (pb) {
                av_freep(&pb->buffer);
                avio_context_free(&pb);
            }
        }
        av_packet_free(&pkt);
        if (code < 0) {
            set_err(err, err_len, why);
        }
        return code;
    };
    if ((r = avformat_open_input(&in, nullptr, av_find_input_format("mpegvideo"), nullptr)) < 0) {
        in = nullptr;
        why = "the video stream: " + av_err(r);
        return done(-1);
    }
    if ((r = avformat_find_stream_info(in, nullptr)) < 0 || in->nb_streams < 1) {
        why = "the video stream's parameters: " + av_err(r);
        return done(-1);
    }
    AVStream* ivs = in->streams[0];
    if ((r = avformat_alloc_output_context2(&out, nullptr, "matroska", path)) < 0) {
        why = "Matroska: " + av_err(r);
        return done(-1);
    }
    AVStream* ovs = avformat_new_stream(out, nullptr);
    avcodec_parameters_copy(ovs->codecpar, ivs->codecpar);
    ovs->codecpar->codec_tag = 0;
    ovs->time_base = ivs->time_base;
    ovs->avg_frame_rate = ivs->r_frame_rate;
    AVStream* oas = nullptr;
    if (pcm && pcm_frames) {
        oas = avformat_new_stream(out, nullptr);
        oas->codecpar->codec_type = AVMEDIA_TYPE_AUDIO;
        oas->codecpar->codec_id = AV_CODEC_ID_PCM_S16LE;
        oas->codecpar->format = AV_SAMPLE_FMT_S16;
        oas->codecpar->sample_rate = rate;
        av_channel_layout_default(&oas->codecpar->ch_layout, channels);
        oas->codecpar->bits_per_coded_sample = 16;
        oas->codecpar->block_align = 2 * channels;
        oas->codecpar->bit_rate = static_cast<int64_t>(rate) * channels * 16;
        oas->time_base = AVRational { 1, rate };
    }
    if ((r = avio_open(&out->pb, path, AVIO_FLAG_WRITE)) < 0) {
        why = std::string("can't write ") + path + ": " + av_err(r);
        return done(-1);
    }
    if ((r = avformat_write_header(out, nullptr)) < 0) {
        why = "the file's header: " + av_err(r);
        return done(-1);
    }
    const size_t kChunk = 1024; // audio frames per packet
    size_t apos = 0;
    auto write_audio_until = [&](double t) {
        while (oas && apos < pcm_frames && static_cast<double>(apos) / rate <= t) {
            size_t n = std::min(kChunk, pcm_frames - apos);
            AVPacket* a = av_packet_alloc();
            av_new_packet(a, static_cast<int>(n * 2 * channels));
            std::memcpy(a->data, pcm + apos * channels, n * 2 * channels);
            a->stream_index = oas->index;
            a->pts = a->dts = av_rescale_q(static_cast<int64_t>(apos), AVRational { 1, rate }, oas->time_base);
            a->duration = av_rescale_q(static_cast<int64_t>(n), AVRational { 1, rate }, oas->time_base);
            av_interleaved_write_frame(out, a);
            av_packet_free(&a);
            apos += n;
        }
    };
    int64_t last_dts = AV_NOPTS_VALUE;
    while (av_read_frame(in, pkt) >= 0) {
        if (pkt->dts == AV_NOPTS_VALUE) {
            pkt->dts = last_dts == AV_NOPTS_VALUE ? 0 : last_dts + 1;
        }
        if (pkt->pts == AV_NOPTS_VALUE) {
            pkt->pts = pkt->dts;
        }
        last_dts = pkt->dts;
        write_audio_until(pkt->dts * av_q2d(ivs->time_base));
        av_packet_rescale_ts(pkt, ivs->time_base, ovs->time_base);
        pkt->stream_index = ovs->index;
        pkt->pos = -1;
        if ((r = av_interleaved_write_frame(out, pkt)) < 0) {
            why = "a picture: " + av_err(r);
            return done(-1);
        }
    }
    write_audio_until(1e30);
    if ((r = av_write_trailer(out)) < 0) {
        why = "the file's end: " + av_err(r);
        return done(-1);
    }
    return done(0);
#else
    (void)path;
    (void)video;
    (void)video_len;
    (void)pcm;
    (void)pcm_frames;
    (void)rate;
    (void)channels;
    set_err(err, err_len, "this imoq_mpeg build writes no movie files (tools/build_ffmpeg.sh)");
    return -1;
#endif
}

} // extern "C"
