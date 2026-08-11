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

    // initial shader build
    GLuint program = build_program("vert.glsl", "frag_lissajous.glsl");
    if (!program) return 1;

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

    printf("%i", WINDOW_WIDTH);
    printf("%i", WINDOW_HEIGHT);

    // render loop
    while (!glfwWindowShouldClose(window)) {
        double now = glfwGetTime();

        // check for shader changes every second
        if (now - last_check > SHADER_CHECK_INTERVAL) {
            time_t vm = file_mtime("vert.glsl");
            time_t fm = file_mtime("frag_lissajous.glsl");
            if (vm != vert_mtime || fm != frag_mtime) {
                GLuint new_prog = build_program("vert.glsl", "frag_lissajous.glsl");
                if (new_prog) {
                    glDeleteProgram(program);
                    program = new_prog;
                    printf("shaders reloaded\n");
                }
                vert_mtime = vm;
                frag_mtime = fm;
            }
            last_check = now;
        }
        
        glClear(GL_COLOR_BUFFER_BIT);
        glUseProgram(program);

        // set uniforms
        int fb_width, fb_height;
        glfwGetFramebufferSize(window, &fb_width, &fb_height);
        glViewport(0, 0, fb_width, fb_height);
        glUniform2f(glGetUniformLocation(program, "u_resolution"), (float)(fb_width), (float)(fb_height));
        glUniform1f(glGetUniformLocation(program, "u_time"), (float)now);

        glBindVertexArray(vao);
        

        float elapsed = (float)glfwGetTime();
        int frame_idx = audio_frame_index(&audio, elapsed);
        if (frame_idx >= audio.num_frames) frame_idx = audio.num_frames - 1;

        smooth_bass  += alpha * (audio.frames[frame_idx].bass  - smooth_bass);
        smooth_mids  += alpha * (audio.frames[frame_idx].mids  - smooth_mids);
        smooth_highs += alpha * (audio.frames[frame_idx].highs - smooth_highs);

        glUniform1f(glGetUniformLocation(program, "u_bass"), smooth_bass);
        glUniform1f(glGetUniformLocation(program, "u_mids"), smooth_mids);
        glUniform1f(glGetUniformLocation(program, "u_highs"), smooth_highs);
        glUniform1f(glGetUniformLocation(program, "u_overall"), audio.frames[frame_idx].overall);

        glDrawArrays(GL_TRIANGLES, 0, 6);

        glfwSwapBuffers(window);
        glfwPollEvents();
    }

    glDeleteProgram(program);
    glDeleteVertexArrays(1, &vao);
    glDeleteBuffers(1, &vbo);
    glfwTerminate();
    audio_free(&audio);
    return 0;
}
