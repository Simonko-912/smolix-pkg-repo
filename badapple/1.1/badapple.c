#include <smolix/libc.h>
#include "badapple_data.h"

static uint32_t frame_pixels[64 * 64];

static void show_frame(int idx) {
    if (idx < 0 || idx >= BA_FRAMES) return;
    /* Frames are packed as 4-bit grayscale (2 pixels per byte, low nibble first). */
    int i = 0;
    for (int b = 0; b < 2048; b++) {
        unsigned char byte = ba_frames[idx * 2048 + b];
        uint32_t lo = (uint32_t)(byte & 0xF) * 17;
        uint32_t hi = (uint32_t)(byte >> 4) * 17;
        frame_pixels[i++] = (lo << 16) | (lo << 8) | lo;
        frame_pixels[i++] = (hi << 16) | (hi << 8) | hi;
    }
    fb_blit(frame_pixels, 64, 64);
}

/* Audio is stored as unsigned 8-bit, expanded to 16-bit s16le on the fly.
 * Keep a couple of seconds queued in the kernel's async PCM ring so video
 * rendering can never stall or stretch the audio timeline. */
static int audio_ok = 1;
static unsigned char pcm_buf[4096];

static void feed_audio(uint32_t *off, uint32_t target) {
    if (target > BA_PCM_LEN) target = BA_PCM_LEN;
    while (audio_ok && *off < target && *off < BA_PCM_LEN) {
        uint32_t chunk = BA_PCM_LEN - *off;
        if (chunk > 2048) chunk = 2048;
        for (uint32_t i = 0; i < chunk; i++) {
            int16_t v = (int16_t)(((int)ba_pcm[*off + i] - 128) * 256);
            pcm_buf[i * 2] = (unsigned char)(v & 0xFF);
            pcm_buf[i * 2 + 1] = (unsigned char)((v >> 8) & 0xFF);
        }
        if (play_pcm(pcm_buf, chunk * 2, 44100, 1) != 0) {
            audio_ok = 0;
            return;
        }
        *off += chunk;
    }
}

int main(int argc, char **argv, char **envp) {
    (void)argc; (void)argv; (void)envp;
    puts("badapple: playing 64x64 Bad Apple (audio requires HDA/SB16; video will play silently without it)");
    uint64_t start = uptime_ms();
    uint32_t off = 0;
    int last_frame = -1;
    for (;;) {
        uint64_t elapsed = uptime_ms() - start;
        /* Feed audio based on wall-clock time, with lookahead absorbed by
         * the kernel ring. This decouples playback speed from fb_blit(). */
        uint64_t feed_ms = elapsed + 2000ULL;
        uint64_t target64 = feed_ms * 44100ULL / 1000ULL;
        uint32_t target = target64 >= BA_PCM_LEN ? BA_PCM_LEN : (uint32_t)target64;
        if (audio_ok) feed_audio(&off, target);
        uint64_t frame64 = elapsed * 30ULL / 1000ULL;
        int frame = frame64 >= BA_FRAMES ? BA_FRAMES - 1 : (int)frame64;
        if (frame != last_frame) {
            last_frame = frame;
            show_frame(frame);
        }
        if (elapsed * 30ULL >= (uint64_t)BA_FRAMES * 1000ULL) break;
        sleep_ms(5);
    }
    if (audio_ok) feed_audio(&off, BA_PCM_LEN);
    /* Let the last buffered audio samples finish before returning. */
    while ((uptime_ms() - start) < 221000ULL) sleep_ms(10);
    puts("badapple: done");
    return 0;
}
