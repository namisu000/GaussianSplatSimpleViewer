#pragma once
// Real-time screen capture for portfolio demo videos.
// The CPU/GPU sort comparison is about stutter, so frames are not rendered
// offline: the window is recorded as it is presented, using ffmpeg's
// desktop-duplication grabber (ddagrab, cursor excluded) and NVENC.
// Requires ffmpeg on PATH.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <GL/glew.h>
#include <GLUT/freeglut.h>
#include <chrono>
#include <cstdio>
#include <string>

// Must run before the window is created so it gets physical pixel sizes.
inline void captureEnableDpiAwareness() {
    SetProcessDPIAware();
}

// Present at the display refresh rate so every recorded frame is complete
// and the recorder is not starved by an uncapped render loop.
inline void captureEnableVsync() {
    typedef BOOL(WINAPI* SwapIntervalFn)(int);
    SwapIntervalFn fn = (SwapIntervalFn)wglGetProcAddress("wglSwapIntervalEXT");
    if (fn) fn(1);
}

// Turns the current GLUT window into a borderless, always-on-top window
// covering exactly the area that will be recorded.
inline void captureMakeBorderlessTopmost(int x, int y, int w, int h) {
    HWND hwnd = WindowFromDC(wglGetCurrentDC());
    if (!hwnd) return;
    SetWindowLongPtr(hwnd, GWL_STYLE, WS_POPUP | WS_VISIBLE);
    SetWindowPos(hwnd, HWND_TOPMOST, x, y, w, h, SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    SetForegroundWindow(hwnd);
}

// Runs ffmpeg in the background to record a screen region of the primary
// monitor for a fixed duration. The first skipSeconds are recorded and
// dropped, so the hitch caused by starting ffmpeg never reaches the clip.
struct ScreenRecorder {
    PROCESS_INFORMATION pi = {};
    bool running = false;

    bool start(const char* outPath, int x, int y, int w, int h, int fps, float skipSeconds, float seconds) {
        char cmd[1024];
        snprintf(cmd, sizeof(cmd),
            "ffmpeg -y -loglevel error -f lavfi "
            "-i ddagrab=output_idx=0:framerate=%d:draw_mouse=0:offset_x=%d:offset_y=%d:video_size=%dx%d "
            "-ss %.3f -t %.3f -c:v h264_nvenc -preset p7 -rc vbr -cq 16 \"%s\"",
            fps, x, y, w, h, skipSeconds, seconds, outPath);
        STARTUPINFOA si = { sizeof(si) };
        if (!CreateProcessA(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
            fprintf(stderr, "[capture] failed to start ffmpeg (%lu)\n", GetLastError());
            return false;
        }
        running = true;
        printf("[capture] recording %dx%d for %.1f s -> %s\n", w, h, seconds, outPath);
        fflush(stdout);
        return true;
    }

    // True once ffmpeg has exited.
    bool finished() {
        if (!running) return true;
        if (WaitForSingleObject(pi.hProcess, 0) != WAIT_OBJECT_0) return false;
        DWORD code = 0;
        GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        running = false;
        printf("[capture] done (ffmpeg exit %lu)\n", code);
        fflush(stdout);
        return true;
    }
};

// Frame-time overlay: the wall-clock interval between presented frames,
// as text plus a scrolling bar graph (one bar per frame, about 4 s at
// 60 Hz), drawn in the bottom-left corner.
struct FrameTimeHud {
    static const int N = 240;
    float ms[N] = {};
    int head = 0;
    std::chrono::steady_clock::time_point last;
    bool started = false;
    double sinceText = 1e9;
    char text[64] = "";

    // Call once per presented frame.
    void tick() {
        auto now = std::chrono::steady_clock::now();
        if (started) {
            float dt = std::chrono::duration<float, std::milli>(now - last).count();
            ms[head] = dt;
            head = (head + 1) % N;
            sinceText += dt;
        }
        last = now;
        started = true;

        // Refresh the numbers a few times per second so they stay readable.
        // Average and worst frame over the last second.
        if (sinceText >= 250.0) {
            float sum = 0, worst = 0;
            int count = 0;
            for (int i = 1; i <= N && sum < 1000.0f; ++i) {
                float v = ms[(head - i + N) % N];
                if (v <= 0) break;
                sum += v;
                if (v > worst) worst = v;
                ++count;
            }
            if (count > 0)
                snprintf(text, sizeof(text), "avg %5.1f ms   max %5.1f ms", sum / count, worst);
            sinceText = 0;
        }
    }

    void draw(int w, int h) {
        const float x0 = 48, y0 = 48;        // bottom-left margin
        const float barW = 2.75f, graphH = 150.0f;
        const float msTop = 100.0f;          // graph ceiling
        const float graphW = N * barW;

        glUseProgram(0);
        glBindVertexArray(0);
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        glOrtho(0, w, 0, h, -1, 1);
        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        // Bars, oldest on the left. Frames slower than 25 ms are highlighted.
        glBegin(GL_QUADS);
        for (int i = 0; i < N; ++i) {
            float v = ms[(head + i) % N];
            float bh = (v > msTop ? msTop : v) / msTop * graphH;
            if (v > 25.0f) glColor4f(0.93f, 0.33f, 0.20f, 1.0f);
            else           glColor4f(1.0f, 1.0f, 1.0f, 0.75f);
            float x = x0 + i * barW;
            glVertex2f(x, y0);
            glVertex2f(x + barW - 0.5f, y0);
            glVertex2f(x + barW - 0.5f, y0 + bh);
            glVertex2f(x, y0 + bh);
        }
        glEnd();

        // 60 fps reference line and baseline.
        glLineWidth(1.5f);
        glBegin(GL_LINES);
        glColor4f(1, 1, 1, 0.35f);
        float ref = y0 + 16.7f / msTop * graphH;
        glVertex2f(x0, ref); glVertex2f(x0 + graphW, ref);
        glVertex2f(x0, y0);  glVertex2f(x0 + graphW, y0);
        glEnd();

        // Numbers above the graph, in a scalable stroke font.
        glEnable(GL_LINE_SMOOTH);
        glLineWidth(3.0f);
        glColor4f(1, 1, 1, 0.95f);
        glPushMatrix();
        glTranslatef(x0, y0 + graphH + 24, 0);
        glScalef(0.25f, 0.25f, 1);
        glutStrokeString(GLUT_STROKE_MONO_ROMAN, (const unsigned char*)text);
        glPopMatrix();
        glDisable(GL_LINE_SMOOTH);
        glLineWidth(1.0f);
    }
};
