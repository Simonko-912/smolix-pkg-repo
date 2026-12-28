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
    nx_fb_blit(frame_pixels, 64, 64);
}

int main(int argc, char **argv, char **envp) {
    (void)argc; (void)argv; (void)envp;
    nx_puts("badapple: playing 64x64 Bad Apple (audio requires HDA/SB16; video will play silently without it)");
    /* Audio stored as unsigned 8-bit, expanded to 16-bit s16le on the fly.
       Feed in 2048 stored bytes (=4096 expanded bytes) so video stays in sync. */
    static unsigned char pcm_buf[4096];
    uint32_t off = 0;
    uint64_t samples = 0;
    int last_frame = -1;
    int audio_ok = 1;
    while (off < BA_PCM_LEN) {
        if (!audio_ok) {
            for (int f = last_frame + 1; f < BA_FRAMES; f++) {
                show_frame(f);
                nx_sleep(33);
            }
            break;
        }
        uint32_t chunk = BA_PCM_LEN - off;
        if (chunk > 2048) chunk = 2048;
        for (uint32_t i = 0; i < chunk; i++) {
            int16_t v = (int16_t)(((int)ba_pcm[off + i] - 128) * 256);
            pcm_buf[i * 2] = (unsigned char)(v & 0xFF);
            pcm_buf[i * 2 + 1] = (unsigned char)((v >> 8) & 0xFF);
        }
        if (nx_play_pcm(pcm_buf, chunk * 2, 44100, 1) != 0) {
            audio_ok = 0;
            continue;
        }
        off += chunk;
        samples += chunk;
        int frame = (int)(samples * 30 / 44100);
        if (frame != last_frame) {
            if (frame >= BA_FRAMES) break;
            last_frame = frame;
            show_frame(frame);
        }
    }
    nx_puts("badapple: done");
    return 0;
}
