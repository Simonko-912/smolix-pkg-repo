#include <smolix/libc.h>
#include "badapple_data.h"

static uint32_t frame_pixels[32 * 32];

static void show_frame(int idx) {
    if (idx < 0 || idx >= BA_FRAMES) return;
    for (int i = 0; i < 32 * 32; i++) {
        int byte = ba_frames[idx * 128 + i / 8];
        int bit = (byte >> (i % 8)) & 1;
        frame_pixels[i] = bit ? 0xFFFFFF : 0x000000;
    }
    nx_fb_blit(frame_pixels, 32, 32);
}

int main(int argc, char **argv, char **envp) {
    (void)argc; (void)argv; (void)envp;
    nx_puts("badapple: playing 32x32 Bad Apple (audio requires HDA; video will play silently without it)");
    /* Feed audio in 4096-byte chunks so video stays in sync.
       4096 bytes = 2048 samples at 44100 Hz mono. */
    uint32_t off = 0;
    uint64_t samples = 0;
    int last_frame = -1;
    int audio_ok = 1;
    while (off < BA_PCM_LEN) {
        if (!audio_ok) {
            /* Fallback: show remaining frames at 30 fps. */
            for (int f = last_frame + 1; f < BA_FRAMES; f++) {
                show_frame(f);
                nx_sleep(33);
            }
            break;
        }
        uint32_t chunk = BA_PCM_LEN - off;
        if (chunk > 4096) chunk = 4096;
        if (nx_play_pcm(ba_pcm + off, chunk, 44100, 1) != 0) {
            audio_ok = 0;
            continue;
        }
        off += chunk;
        samples += chunk / 2;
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
