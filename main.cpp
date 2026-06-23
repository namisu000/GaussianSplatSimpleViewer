#define GLM_ENABLE_EXPERIMENTAL
#define STB_IMAGE_IMPLEMENTATION

#include <GL/glew.h>
#include <GLUT/freeglut.h>
#include <glm.hpp>
#include <gtx/quaternion.hpp>
#include <gtc/matrix_transform.hpp>

#include <iostream>
#include <fstream>
#include <sstream>

#include <string>
#include <vector>
#include <algorithm>
#include <chrono>
#include <cstdio>

#include <tinyply.h>

#include "shaderUtil.h"
#include "stb_image.h"
#include "ReadPlyFile.h"

#include "Gaussian.h"
#include "GpuRadixSorter.h"

using namespace glm;
using namespace std;
using namespace tinyply;


GLuint loadTexture(const char* path) {
    int w, h, ch;
    stbi_set_flip_vertically_on_load(true);
    unsigned char* data = stbi_load(path, &w, &h, &ch, STBI_rgb_alpha);
    if (!data) {
        cerr << "Failed to load texture: " << path << endl;
        return 0;
    }

    GLuint tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
    glGenerateMipmap(GL_TEXTURE_2D);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    stbi_image_free(data);
    return tex;
}

// -- Globals -----------------------------------------------------------------

static GLuint vao = 0, vbo = 0, ebo = 0;
static GLuint shaderProgram = 0;

float g_radius = 5.0f, g_yaw = 0.0f, g_pitch = 0.0f;
float sensitivity = 0.005f; //�ΰ���

vec3 cameraTarget = vec3(0.0f);
vec3 cameraPos = vec3(0.0f, 0.0f, -g_radius);
vec3 up = vec3(0.0f, 1.0f, 0.0f);

float prev_x = 0;
float prev_y = 0;
float g_prev_yaw = 0;
float g_prev_pitch = 0;

bool bPlay = false;
bool LBUTTON = false;

float scaleFactor = 1.0f;

vector <Gaussian> gaussians;
vector<int> indices;

GpuRadixSorter g_sorter;
bool g_useGpuSort = false;
bool g_sortEnabled = true;
bool g_cpuSortEveryFrame = false;

typedef int (WINAPI* WglSwapIntervalProc)(int);
static WglSwapIntervalProc g_setSwapInterval = nullptr;
bool g_vsync = true;

bool g_showAxisX = true, g_showAxisY = true, g_showAxisZ = true;

float width = 800.0f, height = 800.0f;

// -- Function Declarations --------------------------------------------------

int init();
void initBuffers();
void initShaders();
void loadPlyGaussianSplats(const string& path);
void updateCameraPosition();
void sortGaussians();
void renderScene();
void renderAccumulation();
void renderComposite();
void drawFullScreenQuad();
void display();
void reshape(int w, int h);
void mouse(int button, int state, int x, int y);
void motion(int x, int y);
void keyboard(unsigned char key, int x, int y);
void idle();

// -- Initialization ---------------------------------------------------------

int main(int argc, char** argv) {
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_RGBA);
    glutInitContextVersion(4, 3);
    glutInitContextProfile(GLUT_COMPATIBILITY_PROFILE);
    glutInitWindowPosition(200, 200);
    glutInitWindowSize(800, 800);
    glutCreateWindow("Gaussian Splatting");

    if (init())
        return -1;

    printf("[keys] 'g' = toggle CPU std::sort <-> GPU radix sort (currently CPU)\n");
    printf("[keys] 'n' = toggle depth sorting ON/OFF (OFF = freeze order, rotate to see it break)\n");
    printf("[keys] 'f' = CPU sort: threshold(0.5rad) <-> every frame (CPU mode)\n");
    printf("[keys] 'v' = toggle VSync on/off (off = uncapped, for fps showcase)\n");
    printf("[keys] 'x'/'y'/'z' = toggle world axis X(red)/Y(green)/Z(blue) display\n");
    printf("[keys] 'p' = profile GPU sort per-stage timing (GPU mode only)\n");
    fflush(stdout);

    glutDisplayFunc(display);
    glutReshapeFunc(reshape);
    glutMouseFunc(mouse);
    glutMotionFunc(motion);
    glutKeyboardFunc(keyboard);
    glutIdleFunc(idle);
    glutMainLoop();
 
    //�ؾ�����
    //�ε��� ������ ������Ʈ�� ������ (��)
    //GPU�󿡼� ���� (����)
    //�ӵ� �� ������ ~~
    return 0;
}


int init() {
    glewExperimental = GL_TRUE;
    GLenum err = glewInit();
    if (err != GLEW_OK) {
        cerr << "GLEW �ʱ�ȭ ����: " << glewGetErrorString(err) << endl;
        return 1;
    }

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);

    g_setSwapInterval = (WglSwapIntervalProc)wglGetProcAddress("wglSwapIntervalEXT");
    if (g_setSwapInterval) g_setSwapInterval(g_vsync ? 1 : 0);

    loadPlyGaussianSplats("C:\\GS\\Gaussian Splats\\lilly_boquet.ply");
    /// 
    /// shaderball
    /// lilly_boquet
    /// 
    initBuffers();
    initShaders();

    return 0;
}

void initBuffers() {
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glGenBuffers(1, &ebo);

    glBindVertexArray(vao);

    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, gaussians.size() * sizeof(Gaussian), gaussians.data(), GL_DYNAMIC_DRAW);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(indices[0]), indices.data(), GL_DYNAMIC_DRAW);

    // ��ġ
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Gaussian), (void*)offsetof(Gaussian, position));
    // cov3D - 3 vec3 attribute
    for (int i = 0; i < 3; ++i) {
        glEnableVertexAttribArray(1 + i);
        glVertexAttribPointer(1 + i, 3, GL_FLOAT, GL_FALSE, sizeof(Gaussian), (void*)(offsetof(Gaussian, cov3D) + sizeof(vec3) * i));
    }
    // ����
    glEnableVertexAttribArray(4);
    glVertexAttribPointer(4, 3, GL_FLOAT, GL_FALSE, sizeof(Gaussian), (void*)offsetof(Gaussian, color));
    // ������
    glEnableVertexAttribArray(5);
    glVertexAttribPointer(5, 1, GL_FLOAT, GL_FALSE, sizeof(Gaussian), (void*)offsetof(Gaussian, opacity));

    glBindVertexArray(0);
}


void initShaders() {
    shaderProgram = createShaderProgram(
        "vShader.glsl",
        "gShader.glsl",
        "fShader.glsl"
    );
}

void loadPlyGaussianSplats(const string& path) {
    ReadPlyFile::read_ply_file(path, true);

    vec3 minP(FLT_MAX), maxP(-FLT_MAX);
    for (int i = 0; i < ReadPlyFile::ObjectVertCount; i++)
    {
        vec3 position = ReadPlyFile::position[i];

        minP = min(minP, vec3(position.x, position.y, position.z));
        maxP = max(maxP, vec3(position.x, position.y, position.z));

        //quat rotation = quat(ReadPlyFile::rotation[i].w, ReadPlyFile::rotation[i].x, ReadPlyFile::rotation[i].y, ReadPlyFile::rotation[i].z);
        quat rotation = quat(ReadPlyFile::rotation[i].x, ReadPlyFile::rotation[i].y, ReadPlyFile::rotation[i].z, ReadPlyFile::rotation[i].w);
        //quat rotation = quat(ReadPlyFile::rotation[i]);
        vec3 scale =  ReadPlyFile::scale[i];
        vec3 color = ReadPlyFile::color[i];
        float opacity = ReadPlyFile::op[i];

        Gaussian g;
        g.index = i + 1;
        g.position = position;
        g.rotation = rotation;
        g.scale = exp(scale);
        g.opacity = 1/(1+exp(-opacity));
        g.color = color;

        //g.getGaussianInfo();
        
        gaussians.push_back(g);
    }

    vec3 center = (minP + maxP) * 0.5f;
    float diagonal = length(maxP - minP) * 0.3;

    for (auto& g : gaussians) {

        g.position.x = (g.position.x - center.x) / diagonal;
        g.position.y = (g.position.y - center.y) / diagonal;
        g.position.z = (g.position.z - center.z) / diagonal;
        g.scale = g.scale / diagonal;

        g.computeCovariance();
        //g.clampColorAndOpacity();
    }

    indices.resize(gaussians.size());
    sortGaussians();

    std::vector<vec3> positions;
    positions.reserve(gaussians.size());
    for (auto& g : gaussians) positions.push_back(g.position);
    g_sorter.init(positions);
}

// -- Update & Sorting -------------------------------------------------------

void updateCameraPosition() {
    cameraPos.x = cameraTarget.x + g_radius * cos(g_pitch) * sin(g_yaw);
    cameraPos.y = cameraTarget.y + g_radius * sin(g_pitch);
    cameraPos.z = cameraTarget.z - g_radius * cos(g_pitch) * cos(g_yaw);

    glutPostRedisplay();
}


static size_t g_uploadCalls = 0;
static size_t g_uploadBytes = 0;

static void uploadIndices() {
    if (ebo == 0) return;
    const size_t bytes = indices.size() * sizeof(indices[0]);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
    glBufferSubData(GL_ELEMENT_ARRAY_BUFFER, 0, bytes, indices.data());
    ++g_uploadCalls;
    g_uploadBytes += bytes;
}

void sortGaussians() {
    mat4 view = lookAt(cameraPos, cameraTarget, up);
    vector<pair<float, int>> depthIdx;
    depthIdx.reserve(gaussians.size());
    for (int i = 0; i < gaussians.size(); ++i) {
        float d = (view * vec4(gaussians[i].getPosition(), 1)).z;
        depthIdx.emplace_back(d, i);
    }
    sort(depthIdx.begin(), depthIdx.end());

    bool changed = false;
    for (int i = 0; i < (int)depthIdx.size(); ++i) {
        if (indices[i] != depthIdx[i].second) {
            indices[i] = depthIdx[i].second;
            changed = true;
        }
    }

    if (changed)
        uploadIndices();
}

// -- Rendering --------------------------------------------------------------


void drawWorldAxes(float length = 1.0f) {
    mat4 view = lookAt(cameraPos, cameraTarget, up);
    mat4 proj = perspective(radians(45.0f), 800.0f / 800.0f, 0.1f, 100.0f);

    glUseProgram(0);
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(&proj[0][0]);
    glMatrixMode(GL_MODELVIEW);
    glLoadMatrixf(&view[0][0]);

    glBegin(GL_LINES);

    // X�� - ������
    if (g_showAxisX) {
        glColor3f(1, 0, 0);
        glVertex3f(0, 0, 0);
        glVertex3f(length, 0, 0);
    }

    // Y�� - �ʷϻ�
    if (g_showAxisY) {
        glColor3f(0, 1, 0);
        glVertex3f(0, 0, 0);
        glVertex3f(0, length, 0);
    }

    // Z�� - �Ķ���       
    if (g_showAxisZ) {
        glColor3f(0, 0, 1);
        glVertex3f(0, 0, 0);
        glVertex3f(0, 0, length);
    }

    glEnd();
}


void renderScene() {
    mat4 view = lookAt(cameraPos, cameraTarget, up);
    mat4 proj = perspective(radians(45.0f), width / height, 0.1f, 100.0f);

    glBindVertexArray(vao);

    GLsizei drawCount = 0;
    if (g_useGpuSort) {
        if (g_sortEnabled)
            g_sorter.sort(view);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g_sorter.sortedIndexBuffer());
        drawCount = (GLsizei)g_sorter.count();
    }
    else {
        if (g_sortEnabled && (g_cpuSortEveryFrame || abs(g_yaw - g_prev_yaw) > 0.5f || abs(g_pitch - g_prev_pitch) > 0.5f)) {
            sortGaussians();
            g_prev_yaw = g_yaw;
            g_prev_pitch = g_pitch;
        }
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
        drawCount = (GLsizei)indices.size();
    }

    glUseProgram(shaderProgram);

    glUniformMatrix4fv(glGetUniformLocation(shaderProgram, "view"), 1, GL_FALSE, &view[0][0]);
    glUniformMatrix4fv(glGetUniformLocation(shaderProgram, "projection"), 1, GL_FALSE, &proj[0][0]);
    glUniform1f(glGetUniformLocation(shaderProgram, "scaleFactor"), scaleFactor);
    glUniform3f(glGetUniformLocation(shaderProgram, "cameraPosition"), cameraPos.x, cameraPos.y, cameraPos.z);

    glDrawElements(GL_POINTS, drawCount, GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);

    drawWorldAxes(1.0f);

    glutSwapBuffers();
}

void display() {
    using clock = std::chrono::high_resolution_clock;
    static auto   lastReport   = clock::now();
    static int    frames       = 0;
    static double callsAccum   = 0;
    static double bytesAccum   = 0;
    static double frameMsAccum = 0.0;
    static double gpuSortAccum = 0.0;

    g_uploadCalls = 0;
    g_uploadBytes = 0;

    const auto t0 = clock::now();

    glClear(GL_COLOR_BUFFER_BIT);
    renderScene();

    const auto   t1      = clock::now();
    const double frameMs = std::chrono::duration<double, std::milli>(t1 - t0).count();

    ++frames;
    frameMsAccum += frameMs;
    if (g_useGpuSort) {
        callsAccum   += 0;
        bytesAccum   += (double)g_sorter.uploadBytes();
        gpuSortAccum += g_sorter.lastSortMs();
    }
    else {
        callsAccum   += (double)g_uploadCalls;
        bytesAccum   += (double)g_uploadBytes;
    }

    if (std::chrono::duration<double>(t1 - lastReport).count() >= 1.0) {
        if (g_useGpuSort) {
            printf("[perf][GPU] %d fps | idx uploads/frame 0 | sort bytes/frame %.0f | "
                   "dispatches %u | GPU sort %.3f ms | CPU frame %.3f ms\n",
                frames, bytesAccum / frames, g_sorter.dispatchCount(),
                gpuSortAccum / frames, frameMsAccum / frames);
        }
        else {
            printf("[perf][CPU] %d fps | idx uploads/frame %.2f | bytes/frame %.0f | "
                   "CPU frame %.3f ms\n",
                frames, callsAccum / frames, bytesAccum / frames, frameMsAccum / frames);
        }
        fflush(stdout);
        frames = 0; callsAccum = 0; bytesAccum = 0; frameMsAccum = 0.0; gpuSortAccum = 0.0;
        lastReport = t1;
    }
}

// -- Callbacks --------------------------------------------------------------

void reshape(int w, int h) {
    if (h == 0) h = 1;
    width = (float)w;
    height = (float)h;
    glViewport(0, 0, w, h);
    glutPostRedisplay();
}


void mouse(int button, int state, int x, int y)
{
    if (button == GLUT_LEFT_BUTTON && !bPlay)
    {
        if (state == GLUT_DOWN)
        {
            LBUTTON = true;
            prev_x = x;
            prev_y = y;
            g_prev_yaw = g_yaw;
            g_prev_pitch = g_pitch;
        }
        else if (state == GLUT_UP)
        {
            LBUTTON = false;
        }
    }
    else if (button == 3) //�� �� (���������)
    {
        g_radius -= 0.05f;

        if (g_radius <= 0.5f)
            g_radius = 0.5f;

        updateCameraPosition();
    }
    else if (button == 4)
    {
        g_radius += 0.05f;
        if (g_radius >= 20.0f)
            g_radius = 20.0f;

        updateCameraPosition();
    }
}

void motion(int x, int y)
{
    if (LBUTTON)
    {
        float dx = (x - prev_x) * sensitivity;
        float dy = (y - prev_y) * sensitivity;

        g_yaw += dx;
        g_pitch += dy;

        prev_x = x;
        prev_y = y;

        if (g_pitch > 1.5) g_pitch = 1.5;
        if (g_pitch < -1.5) g_pitch = -1.5;

        updateCameraPosition();
    }
}

void keyboard(unsigned char key, int x, int y) {
    if (key == 'q' || key == 'Q') {
        cout << "ScaleFactor : " << scaleFactor << endl;
        scaleFactor += 0.05f;
        glutPostRedisplay();
    }

    if (key == 'w' || key == 'W') {
        cout << "ScaleFactor : " << scaleFactor << endl;
        scaleFactor -= 0.05f;
        glutPostRedisplay();
    }

    if (key == '1')
    {
        bPlay = !bPlay;
    }

    if (key == 'p' || key == 'P')
    {
        if (g_useGpuSort) {
            mat4 view = lookAt(cameraPos, cameraTarget, up);
            g_sorter.profile(view);
        }
        else {
            printf("[profile] switch to GPU mode first (press 'g') to profile the GPU sort\n");
            fflush(stdout);
        }
    }

    if (key == 'g' || key == 'G')
    {
        g_useGpuSort = !g_useGpuSort;
        printf("[sort] switched to %s\n", g_useGpuSort ? "GPU radix" : "CPU std::sort");
        if (g_useGpuSort) {
            mat4 view = lookAt(cameraPos, cameraTarget, up);
            g_sorter.sort(view);
            g_sorter.verifyAgainstCPU(view);
        }
        else {
            g_prev_yaw = g_yaw + 100.0f;
        }
        fflush(stdout);
        glutPostRedisplay();
    }

    if (key == 'n' || key == 'N')
    {
        g_sortEnabled = !g_sortEnabled;
        printf("[sort] depth sorting %s\n", g_sortEnabled ? "ON" : "OFF (frozen, rotate to see artifacts)");
        if (g_sortEnabled) g_prev_yaw = g_yaw + 100.0f;
        fflush(stdout);
        glutPostRedisplay();
    }

    if (key == 'f' || key == 'F')
    {
        g_cpuSortEveryFrame = !g_cpuSortEveryFrame;
        printf("[sort] CPU sort mode: %s\n", g_cpuSortEveryFrame ? "EVERY frame" : "threshold (0.5 rad)");
        g_prev_yaw = g_yaw + 100.0f;
        fflush(stdout);
        glutPostRedisplay();
    }

    if (key == 'v' || key == 'V')
    {
        g_vsync = !g_vsync;
        if (g_setSwapInterval) g_setSwapInterval(g_vsync ? 1 : 0);
        printf("[vsync] %s\n", g_vsync ? "ON (capped to refresh)" : "OFF (uncapped)");
        fflush(stdout);
        glutPostRedisplay();
    }

    if (key == 'x' || key == 'X')
    {
        g_showAxisX = !g_showAxisX;
        printf("[axes] X (red) %s\n", g_showAxisX ? "ON" : "OFF");
        fflush(stdout);
        glutPostRedisplay();
    }

    if (key == 'y' || key == 'Y')
    {
        g_showAxisY = !g_showAxisY;
        printf("[axes] Y (green) %s\n", g_showAxisY ? "ON" : "OFF");
        fflush(stdout);
        glutPostRedisplay();
    }

    if (key == 'z' || key == 'Z')
    {
        g_showAxisZ = !g_showAxisZ;
        printf("[axes] Z (blue) %s\n", g_showAxisZ ? "ON" : "OFF");
        fflush(stdout);
        glutPostRedisplay();
    }

    if (key == 'a' || key == 'A')
    {
        for (Gaussian& g : gaussians) {
            g.setRotation(angleAxis(radians(5.0f), vec3(1, 0, 0)) * g.getRotation());
            g.computeCovariance();
        }

        glutPostRedisplay();
    }

    if (key == 's' || key == 'S')
    {
        for (Gaussian& g : gaussians) {
            g.setRotation(angleAxis(radians(5.0f), vec3(0, 1, 0)) * g.getRotation());
            g.computeCovariance();
        }
        glutPostRedisplay();
    }

    if (key == 'd' || key == 'D')
    {

        for (Gaussian& g : gaussians) {
            g.setRotation(angleAxis(radians(5.0f), vec3(0, 0, 1)) * g.getRotation());

            g.computeCovariance();
        }
        glutPostRedisplay();
    }
}

void idle() {
    using clock = std::chrono::high_resolution_clock;
    static auto last = clock::now();
    auto now = clock::now();
    float dt = (float)std::chrono::duration<double>(now - last).count();
    last = now;
    if (dt > 0.1f) dt = 0.1f;

    if (bPlay)
    {
        const float autoRotateSpeed = 1.5f; // radians/sec, frame-rate independent
        g_yaw += autoRotateSpeed * dt;
        updateCameraPosition();
    }
    else
    {
        glutPostRedisplay();
    }
}