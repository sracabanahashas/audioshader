#ifndef AUDIO_H
#define AUDIO_H

typedef struct {
    float bass;
    float mids;
    float highs;
    float overall;
} audio_frame_t;

typedef struct {
    audio_frame_t *frames;
    int            num_frames;
    int            sample_rate;
    int            hop_size;
} audio_data_t;

// load WAV, run FFT on all frames, return populated audio_data_t
// returns 1 on success, 0 on failure
int audio_load(const char *wav_path, audio_data_t *audio);

// get the frame index corresponding to elapsed time in seconds
int audio_frame_index(const audio_data_t *audio, float elapsed_seconds);

// free memory allocated by audio_load
void audio_free(audio_data_t *audio);

#endif