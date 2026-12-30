// The graphics chip through OpenGL 2.1, which every driver on Linux offers.
#pragma once
#include "../../core/program.hpp"

#include <SDL.h>
#include <SDL_opengl.h>
#include <SDL_opengl_glext.h>

#include <cstdio>

class GlGpu : public playlink::Gpu {
public:
    // The size of the canvas; it is shown as large as it fits into the window.
    bool start(int width, int height) {
        width_ = width; height_ = height;
        auto get = [](auto& f, const char* name) { return (f = (std::decay_t<decltype(f)>)SDL_GL_GetProcAddress(name)) != nullptr; };
        if (!get(createShader, "glCreateShader") || !get(shaderSource, "glShaderSource") || !get(compileShader, "glCompileShader") ||
            !get(createProgram, "glCreateProgram") || !get(attachShader, "glAttachShader") || !get(bindAttrib, "glBindAttribLocation") ||
            !get(linkProgram, "glLinkProgram") || !get(getProgram, "glGetProgramiv") || !get(useProgram, "glUseProgram") ||
            !get(getUniform, "glGetUniformLocation") || !get(uniform4, "glUniform4f") || !get(uniform2, "glUniform2f") ||
            !get(genBuffers, "glGenBuffers") || !get(bindBuffer, "glBindBuffer") || !get(bufferData, "glBufferData") ||
            !get(enableAttrib, "glEnableVertexAttribArray") || !get(attribPointer, "glVertexAttribPointer")) return false;
        const GLuint program = createProgram();
        attach(program, GL_VERTEX_SHADER,
               "#version 120\nattribute vec4 v; uniform vec2 size; varying vec2 at;\n"
               "void main() { at = v.zw; gl_Position = vec4(v.x / size.x * 2.0 - 1.0, 1.0 - v.y / size.y * 2.0, 0.0, 1.0); }");
        attach(program, GL_FRAGMENT_SHADER,
               "#version 120\nuniform sampler2D picture; uniform vec4 tint; varying vec2 at;\nvoid main() { gl_FragColor = texture2D(picture, at) * tint; }");
        bindAttrib(program, 0, "v");
        linkProgram(program);
        GLint linked = 0;
        getProgram(program, GL_LINK_STATUS, &linked);
        if (!linked) return false;
        useProgram(program);
        uniform2(getUniform(program, "size"), (float)width, (float)height);
        tint_ = getUniform(program, "tint");
        GLuint buffer;
        genBuffers(1, &buffer);
        bindBuffer(GL_ARRAY_BUFFER, buffer);
        enableAttrib(0);
        attribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), nullptr);
        glGetIntegerv(GL_MAX_TEXTURE_SIZE, &largest_);
        glEnable(GL_BLEND);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glClearColor(0, 0, 0, 1);
        return true;
    }

    // Where the canvas lies in a window of this size, in its pixels.
    SDL_Rect place(int w, int h) const {
        const float k = std::min((float)w / width_, (float)h / height_);
        const int cw = (int)(width_ * k + 0.5f), ch = (int)(height_ * k + 0.5f);
        return {(w - cw) / 2, (h - ch) / 2, cw, ch};
    }
    void begin(int w, int h) {
        const SDL_Rect r = place(w, h);
        glClear(GL_COLOR_BUFFER_BIT);
        glViewport(r.x, h - r.y - r.h, r.w, r.h);
    }

    int create(int w, int h, const uint32_t* px, int stride) override {
        if (w <= 0 || h <= 0 || w > largest_ || h > largest_) return 0;
        while (glGetError() != GL_NO_ERROR) {}
        GLuint id = 0;
        glGenTextures(1, &id);
        bind((int)id);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, stride);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
        if (glGetError() == GL_NO_ERROR) return (int)id;
        release((int)id);
        return 0;
    }
    void update(int texture, int x, int y, int w, int h, const uint32_t* px, int stride) override {
        bind(texture);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, stride);
        glTexSubImage2D(GL_TEXTURE_2D, 0, x, y, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px);
    }
    void release(int texture) override {
        const GLuint id = (GLuint)texture;
        glDeleteTextures(1, &id);
        if (bound_ == texture) bound_ = 0;
    }
    void triangles(int texture, const Vertex* v, int count, uint32_t tint, bool light) override {
        if (!texture || count < 3) return;
        bind(texture);
        uniform4(tint_, (tint & 255) / 255.f, (tint >> 8 & 255) / 255.f, (tint >> 16 & 255) / 255.f, (tint >> 24) / 255.f);
        glBlendFunc(GL_SRC_ALPHA, light ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
        bufferData(GL_ARRAY_BUFFER, count * (GLsizeiptr)sizeof(Vertex), v, GL_STREAM_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, count);
    }

    int width() const { return width_; }
    int height() const { return height_; }

private:
    void bind(int texture) { if (bound_ != texture) glBindTexture(GL_TEXTURE_2D, (GLuint)(bound_ = texture)); }
    void attach(GLuint program, GLenum kind, const char* text) {
        const GLuint s = createShader(kind);
        shaderSource(s, 1, &text, nullptr);
        compileShader(s);
        attachShader(program, s);
    }
    int width_ = 0, height_ = 0, bound_ = 0;
    GLint tint_ = 0, largest_ = 2048;
    PFNGLCREATESHADERPROC createShader; PFNGLSHADERSOURCEPROC shaderSource; PFNGLCOMPILESHADERPROC compileShader; PFNGLCREATEPROGRAMPROC createProgram;
    PFNGLATTACHSHADERPROC attachShader; PFNGLBINDATTRIBLOCATIONPROC bindAttrib; PFNGLLINKPROGRAMPROC linkProgram; PFNGLGETPROGRAMIVPROC getProgram;
    PFNGLUSEPROGRAMPROC useProgram; PFNGLGETUNIFORMLOCATIONPROC getUniform; PFNGLUNIFORM4FPROC uniform4; PFNGLUNIFORM2FPROC uniform2;
    PFNGLGENBUFFERSPROC genBuffers; PFNGLBINDBUFFERPROC bindBuffer; PFNGLBUFFERDATAPROC bufferData; PFNGLENABLEVERTEXATTRIBARRAYPROC enableAttrib;
    PFNGLVERTEXATTRIBPOINTERPROC attribPointer;
};
