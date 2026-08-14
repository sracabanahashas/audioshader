#include "audio.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <sys/stat.h>

#include <OpenGL/gl3.h>
#include <GLFW/glfw3.h>

#define WINDOW_WIDTH 800
#define WINDOW_HEIGHT 600
#define SHADER_CHECK_INTERVAL 1.0 // seconds between hot-reload checks

// read entire file into a heap-allocated string
char *read_file(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) {
        fprintf(stderr, "cannot open %s\n", path);
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    rewind(f);
    char *buf= malloc(len + 1);
    fread(buf, 1, len, f);
    buf[len] = '\0';
    fclose(f);
    return buf;
}

// compile one shader stage, print errors if any
GLuint compile_shader(GLenum type, const char *src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    GLint ok;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetShaderInfoLog(s, 512, NULL, log);
        fprintf(stderr, "shader error: \n%s\n", log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

// link vert + frag into a program
GLuint build_program(const char *vert_path, const char *frag_path) {
    char *vsrc = read_file(vert_path);
    char *fsrc = read_file(frag_path);
    if (!vsrc || !fsrc) {
        free(vsrc);
        free(fsrc);
        return 0;
    }

    GLuint vert = compile_shader(GL_VERTEX_SHADER, vsrc);
    GLuint frag = compile_shader(GL_FRAGMENT_SHADER, fsrc);
    free(vsrc);
    free(fsrc);
    if (!vert || !frag) return 0;

    GLuint prog = glCreateProgram();
    glAttachShader(prog, vert);
    glAttachShader(prog, frag);
    glLinkProgram(prog);
    glDeleteShader(vert);
    glDeleteShader(frag);

    GLint ok;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetProgramInfoLog(prog, 512, NULL, log);
        fprintf(stderr, "link error:\n%s\n", log);
        glDeleteProgram(prog);
        return 0;
    }
    return prog;
}

// get file modification time
time_t file_mtime(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 ? st.st_mtime : 0;
}

// texture build
GLuint create_texture(int width, int height) {
    GLuint tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, width, height, 0, GL_RGBA, GL_FLOAT, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);
    return tex;
}

// framebuffer object build
GLuint create_fbo(GLuint texture) {
    GLuint fbo;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        fprintf(stderr, "framebuffer incomplete\n");
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return fbo;
}

// seed texture
void seed_texture(GLuint tex, int width, int height) {
    float *data = malloc(width * height * 4 * sizeof(float));
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            int idx = (y * width + x) * 4;
            data[idx + 0] = 1.0f; // A = 1 everywhere
            data[idx + 1] = 0.0f; // B = 0 everywhere
            data[idx + 2] = 0.0f;
            data[idx + 3] = 1.0f;

            // seed B in a small center region
            int cx = width / 2, cy = height / 2;
            int radius = 20;
            int dx = x - cx, dy = y - cy;
            if (dx * dx + dy * dy < radius * radius) {
                data[idx + 0] = 0.5f;
                data[idx + 1] = 0.25f;
            }
        }
    }
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RGBA, GL_FLOAT, data);
    glBindTexture(GL_TEXTURE_2D, 0);
    free(data);
}

// render mode enum
typedef enum {
    MODE_LISSAJOUS = 0,
    MODE_REACTION_DIFFUSION = 1,
    MODE_RAYMARCHER = 2
} render_mode_t;

static render_mode_t current_mode = MODE_LISSAJOUS;

void key_callback(GLFWwindow *window, int key, int scancode, int action, int mods) {
    if (action !=GLFW_PRESS) return;
    if (key == GLFW_KEY_1) current_mode = MODE_LISSAJOUS;
    if (key == GLFW_KEY_2) current_mode = MODE_REACTION_DIFFUSION;
    if (key == GLFW_KEY_3) current_mode = MODE_RAYMARCHER;
    if (key == GLFW_KEY_ESCAPE) glfwSetWindowShouldClose(window, 1);
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        fprintf(stderr, "usage: %s <file.wav>\n", argv[0]);
        return 1;
    }
    
    // init GLFW
    if (!glfwInit()) {
        fprintf(stderr, "glfw init failed\n"); 
        return 1;
    }

    // request OpenGL 3.3 core (required on macOS)
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE); // required on macOS

    GLFWwindow *window = glfwCreateWindow(WINDOW_WIDTH, WINDOW_HEIGHT, "audio_shader", NULL, NULL);
    if (!window) {
        fprintf(stderr, "window creation failed\n");
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);

    // fullscreen quad; two triangles covering clip space
    float verts[] = {
        -1.f, -1.f,     1.f, -1.f,      1.f, 1.f,
        -1.f, -1.f,     1.f, 1.f,       -1.f, 1.f
    };
    GLuint vao, vbo;
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);

    // register key callback
    glfwSetKeyCallback(window, key_callback);

    // build shader programs
    GLuint prog_lissajous = build_program("vert.glsl", "frag_lissajous.glsl");
    GLuint prog_sim = build_program("vert.glsl", "sim.glsl");
    GLuint prog_rd = build_program("vert.glsl", "rd_display.glsl");
    if (!prog_lissajous || !prog_sim || !prog_rd) return 1;

    // ping-pong textures and FBOs
    int fb_width, fb_height;
    glfwGetFramebufferSize(window, &fb_width, &fb_height);

    GLuint tex[2], fbo[2];
    tex[0] = create_texture(fb_width, fb_height);
    tex[1] = create_texture(fb_width, fb_height);
    fbo[0] = create_fbo(tex[0]);
    fbo[1] = create_fbo(tex[1]);
    seed_texture(tex[0], fb_width, fb_height);

    int ping = 0, pong = 1;

    // hot reload state
    time_t vert_mtime = file_mtime("vert.glsl");
    time_t frag_mtime = file_mtime("frag_lissajous.glsl");
    double last_check = glfwGetTime();

    audio_data_t audio;
    if (!audio_load(argv[1], &audio)) {
        fprintf(stderr, "failed to load audio\n");
        glfwTerminate();
        return 1;
    }

    // audio smoothing
    float smooth_bass  = 0.0f;
    float smooth_mids  = 0.0f;
    float smooth_highs = 0.0f;
    float alpha = 0.01f;

    audio_start_playback(argv[1]);

    // render loop
    while (!glfwWindowShouldClose(window)) {
        double now = glfwGetTime();

        // check for shader changes every second (hot reload check)
        if (now - last_check > SHADER_CHECK_INTERVAL) {
            time_t vm = file_mtime("vert.glsl");
            time_t fm = file_mtime("frag_lissajous.glsl");
            if (vm != vert_mtime || fm != frag_mtime) {
                GLuint new_prog = build_program("vert.glsl", "frag_lissajous.glsl");
                if (new_prog) {
                    glDeleteProgram(prog_lissajous);
                    prog_lissajous = new_prog;
                    printf("lissajous shader reloaded\n");
                }
                vert_mtime = vm;
                frag_mtime = fm;
            }
            last_check = now;
        }
        
        // audio frame lookup
        float elapsed = (float)now;
        int frame_idx = audio_frame_index(&audio, elapsed);
        if (frame_idx >= audio.num_frames) frame_idx = audio.num_frames - 1;

        smooth_bass  += alpha * (audio.frames[frame_idx].bass  - smooth_bass);
        smooth_mids  += alpha * (audio.frames[frame_idx].mids  - smooth_mids);
        smooth_highs += alpha * (audio.frames[frame_idx].highs - smooth_highs);

        // set uniforms
        glfwGetFramebufferSize(window, &fb_width, &fb_height);
        glViewport(0, 0, fb_width, fb_height);

        if (current_mode == MODE_LISSAJOUS) {
            // render directly to screen
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glClear(GL_COLOR_BUFFER_BIT);
            glUseProgram(prog_lissajous);
            glUniform2f(glGetUniformLocation(prog_lissajous, "u_resolution"), (float)(fb_width), (float)(fb_height));
            glUniform1f(glGetUniformLocation(prog_lissajous, "u_time"), (float)now);
            glUniform1f(glGetUniformLocation(prog_lissajous, "u_bass"), smooth_bass);
            glUniform1f(glGetUniformLocation(prog_lissajous, "u_mids"), smooth_mids);
            glUniform1f(glGetUniformLocation(prog_lissajous, "u_highs"), smooth_highs);
            glUniform1f(glGetUniformLocation(prog_lissajous, "u_overall"), audio.frames[frame_idx].overall);
            glBindVertexArray(vao);
            glDrawArrays(GL_TRIANGLES, 0, 6);

        } else if (current_mode == MODE_REACTION_DIFFUSION) {
            // simulation passes
            for (int step = 0; step < 8; step++) {
                glBindFramebuffer(GL_FRAMEBUFFER, fbo[pong]);
                glViewport(0, 0, fb_width, fb_height);
                glUseProgram(prog_sim);
                glActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_2D, tex[ping]);
                glUniform1i(glGetUniformLocation(prog_sim, "u_state"), 0);
                glUniform2f(glGetUniformLocation(prog_sim, "u_resolution"), (float)(fb_width), (float)(fb_height));
                glUniform1f(glGetUniformLocation(prog_sim, "u_time"), (float)now);
                glUniform1f(glGetUniformLocation(prog_sim, "u_bass"), smooth_bass);
                glUniform1f(glGetUniformLocation(prog_sim, "u_mids"), smooth_mids);
                glUniform1f(glGetUniformLocation(prog_sim, "u_highs"), smooth_highs);
                glUniform1f(glGetUniformLocation(prog_sim, "u_overall"), audio.frames[frame_idx].overall);
                glBindVertexArray(vao);
                glDrawArrays(GL_TRIANGLES, 0, 6);
                int tmp = ping; ping = pong; pong = tmp;
            }

            // display pass
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glViewport(0, 0, fb_width, fb_height);
            glUseProgram(prog_rd);
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, tex[ping]);
            glUniform1i(glGetUniformLocation(prog_rd, "u_state"), 0);
            glUniform2f(glGetUniformLocation(prog_rd, "u_resolution"),
                        (float)fb_width, (float)fb_height);
            glUniform1f(glGetUniformLocation(prog_rd, "u_bass"),   smooth_bass);
            glUniform1f(glGetUniformLocation(prog_rd, "u_mids"),   smooth_mids);
            glUniform1f(glGetUniformLocation(prog_rd, "u_highs"),  smooth_highs);
            glUniform1f(glGetUniformLocation(prog_rd, "u_overall"),
                        audio.frames[frame_idx].overall);
            glBindVertexArray(vao);
            glDrawArrays(GL_TRIANGLES, 0, 6);
        }

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    audio_stop_playback();
    glDeleteTextures(2, tex);
    glDeleteFramebuffers(2, fbo);
    glDeleteProgram(prog_lissajous);
    glDeleteProgram(prog_sim);
    glDeleteProgram(prog_rd);
    glDeleteVertexArrays(1, &vao);
    glDeleteBuffers(1, &vbo);
    glfwTerminate();
    audio_free(&audio);
    return 0;
}
