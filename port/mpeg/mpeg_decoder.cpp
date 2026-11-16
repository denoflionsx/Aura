// Movie decoder library (see mpg_api.h): FFmpeg's MPEG-2 parser splits the elementary stream
// into pictures, its decoder returns them in display order.
#include "mpg_api.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/frame.h>
}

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
        if (send_now(d, p.data(), static_cast<int>(p.size())) == AVERROR(EAGAIN)) {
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
    d.waiting.emplace_back(data, data + size);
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
