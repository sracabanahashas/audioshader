#include "audio.h"
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <math.h>
#include <fftw3.h>

#ifndef M_PI
    #define M_PI 3.14159265358979323846
#endif

#pragma pack(push, 1)
typedef struct {
    char     riff_id[4];
    uint32_t overall_size;
    char     wave_id[4];
    char     fmt_id[4];
    uint32_t fmt_size;
    uint16_t audio_format;
    uint16_t num_channels;
    uint32_t sample_rate;
    uint32_t byte_rate;
    uint16_t block_align;
    uint16_t bits_per_sample;
    char     data_id[4];
    uint32_t data_size;
} wav_header_t;
#pragma pack(pop)

#define WINDOW_SIZE 1024
#define HOP_SIZE 512

// frequency band bin boundaries (for 44100hz, window 1024)
// recompute if sample rate differs: bin = freq / (sample_rate / window_size)
#define BIN_BASS_LOW 1
#define BIN_BASS_HIGH 5 // ~250hz
#define BIN_MID_HIGH 92 // ~4000hz
// highs: BIN_MID_HIGH+1 to WINDOW_SIZE/2

// apply hann window to input samples in place
void apply_hann(double *buf, int size) {
    for (int i = 0; i < size; i++) {
        double w = 0.5 * (1.0 - cos(2.0 * M_PI * i / (size - 1)));
        buf[i] *= w;
    }
}

// compute magnitude of a complex fftw bin
float bin_magnitude(fftw_complex c) {
    return sqrtf((float)(c[0] * c[0] + c[1] * c[1]));
}

// sum magnitudes across a range of bins
float band_energy(fftw_complex *out, int low_bin, int high_bin) {
    float energy = 0.0f;
    for (int i = low_bin; i <= high_bin; i++) {
        energy += bin_magnitude(out[i]);
    }
    energy /= (high_bin - low_bin + 1); // average across bins
    return energy; 
}

int audio_load(const char *wav_path, audio_data_t *audio) {

    // open and read wav file
    FILE *f = fopen(wav_path, "rb");
    if (!f) {
        fprintf(stderr, "cannot open %s\n", wav_path);
        return 0;
    }

    // grab header info from wav
    wav_header_t header;
    fread(&header, sizeof(wav_header_t), 1, f);

    printf("sample rate:  %u Hz\n", header.sample_rate);
    printf("channels:     %u\n", header.num_channels);
    printf("bit depth:    %u\n", header.bits_per_sample);

    // build sample buffer
    int num_samples = header.data_size / (header.bits_per_sample / 8);
    int16_t *samples;

    // check if stereo and mix to mono if so
    if (header.num_channels == 2) {
        int mono_count = num_samples / 2;
        int16_t *stereo = malloc(num_samples * sizeof(int16_t));
        if (!stereo) {
            fprintf(stderr, "malloc failed\n");
            return 0;
        }
        fread(stereo, sizeof(int16_t), num_samples, f);
        fclose(f);

        samples = malloc(mono_count *sizeof(int16_t));
        if (!samples) {
            fprintf(stderr, "malloc failed\n");
            free(stereo);
            return 0;
        }
        for (int i = 0; i < mono_count; i++) {
            samples[i] = (int16_t)((stereo[i*2] + stereo[i*2+1]) / 2);
        }
        free(stereo);
        num_samples = mono_count;
    } else {    // already in mono
        samples = malloc(num_samples * sizeof(int16_t));
        if (!samples) {
            fprintf(stderr, "malloc failed\n");
            return 0;
        }
        fread(samples, sizeof(int16_t), num_samples, f);
        fclose(f);
    }

    // fftw setup
    double *fft_in = fftw_alloc_real(WINDOW_SIZE);
    fftw_complex *fft_out = fftw_alloc_complex(WINDOW_SIZE / 2 + 1);
    fftw_plan plan = fftw_plan_dft_r2c_1d(WINDOW_SIZE, fft_in, fft_out, FFTW_MEASURE);

    // compute number of frames with overlap
    int num_frames = (num_samples - WINDOW_SIZE) / HOP_SIZE + 1;
    audio_frame_t *frames = malloc(num_frames * sizeof(audio_frame_t));
    if (!frames) {
        fprintf(stderr, "malloc failed\n");
        return 0;
    }

    printf("window size:  %d samples\n", WINDOW_SIZE);
    printf("hop size:     %d samples\n", HOP_SIZE);
    printf("frames:       %d\n", num_frames);
    printf("time res:     %.1f ms\n", 1000.0f * HOP_SIZE / header.sample_rate);

    // processing loop

    for (int frame = 0; frame < num_frames; frame++) {
        int offset = frame * HOP_SIZE;

        // copy window into fft input buffer, converting int16 to double
        for (int i = 0; i < WINDOW_SIZE; i++) {
            fft_in[i] = (double)samples[offset + i] / 32767.0;
        }
    

        // apply hann window to reduce spectral leakage
        apply_hann(fft_in, WINDOW_SIZE);

        // run fft
        fftw_execute(plan);

        // extract frequency bands
        frames[frame].bass = band_energy(fft_out, BIN_BASS_LOW, BIN_BASS_HIGH);
        frames[frame].mids = band_energy(fft_out, BIN_BASS_HIGH + 1, BIN_MID_HIGH);
        frames[frame].highs = band_energy(fft_out, BIN_MID_HIGH + 1, WINDOW_SIZE / 2);

        // overall: RMS of input window
        double rms = 0.0;
        for (int i = 0; i < WINDOW_SIZE; i++) {
            rms += fft_in[i] * fft_in[i];
        }
        frames[frame].overall = (float)sqrt(rms / WINDOW_SIZE);
    }

    // find per-band maximums
    float max_bass = 0.0f, max_mids = 0.0f, max_highs = 0.0f;
    for (int i = 0; i < num_frames; i++) {
        if (frames[i].bass > max_bass) max_bass = frames[i].bass;
        if (frames[i].mids  > max_mids)  max_mids  = frames[i].mids;
        if (frames[i].highs > max_highs) max_highs = frames[i].highs;
    }

    // normalize each band to 0.0 - 1.0
    for (int i = 0; i < num_frames; i++) {
        frames[i].bass /= max_bass;
        frames[i].mids /= max_mids;
        frames[i].highs /= max_highs;
    }

    // print first 10 frames as sanity check
    printf("\nfirst 10 frames:\n");
    printf("%-8s %-10s %-10s %-10s %-10s\n", "frame", "bass", "mids", "highs", "overall");
    for (int i = 0; i < 10 && i < num_frames; i++) {
        printf("%-8d %-10.4f %-10.4f %-10.4f %-10.4f\n", i,
               frames[i].bass, frames[i].mids,
               frames[i].highs, frames[i].overall);
    }

    printf("\nmiddle 10 frames:\n");
    printf("%-8s %-10s %-10s %-10s %-10s\n", "frame", "bass", "mids", "highs", "overall");
    for (int i = num_frames/2; i < num_frames/2 + 10; i++) {
        printf("%-8d %-10.4f %-10.4f %-10.4f %-10.4f\n", i,
               frames[i].bass, frames[i].mids,
               frames[i].highs, frames[i].overall);
    }

    audio->frames = frames;
    audio->num_frames = num_frames;
    audio->sample_rate = header.sample_rate;
    audio->hop_size = HOP_SIZE;

    // cleanup
    fftw_destroy_plan(plan);
    fftw_free(fft_in);
    fftw_free(fft_out);
    free(samples);

    return 1;
}

int audio_frame_index(const audio_data_t *audio, float elapsed_seconds) {
    return (int)(elapsed_seconds * audio->sample_rate / audio->hop_size);
}

void audio_free(audio_data_t *audio) {
    free(audio->frames);
}

static ma_engine engine;

int audio_start_playback(const char *wav_path) {
    if (ma_engine_init(NULL, &engine) != MA_SUCCESS) {
        fprintf(stderr, "failed to init audio engine\n");
        return 0;
    }
    if (ma_engine_play_sound(&engine, wav_path, NULL) != MA_SUCCESS) {
        fprintf(stderr, "failed to play audio\n");
        return 0;
    }
    return 1;
}

void audio_stop_playback() {
    ma_engine_uninit(&engine);
}