#include "GpuRadixSorter.h"
#include <gtc/type_ptr.hpp>
#include <algorithm>
#include <utility>
#include <fstream>
#include <sstream>
#include <iostream>

static std::string readTextFile(const char* path) {
    std::ifstream f(path);
    if (!f.is_open()) { std::cerr << "compute shader open failed: " << path << std::endl; return ""; }
    std::stringstream ss; ss << f.rdbuf(); return ss.str();
}

static const GLuint kBinCount  = 256;
static const GLuint kWorkGroup = 256;
static const int    kDigits    = 4;

GLuint GpuRadixSorter::compileComputeProgram(const char* path) {
    std::string src = readTextFile(path);
    const char* csrc = src.c_str();
    GLuint sh = glCreateShader(GL_COMPUTE_SHADER);
    glShaderSource(sh, 1, &csrc, nullptr);
    glCompileShader(sh);
    GLint ok = 0; glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) { char log[1024]; glGetShaderInfoLog(sh, 1024, nullptr, log);
        std::cerr << "compute compile error (" << path << "):\n" << log << std::endl; }
    GLuint prog = glCreateProgram();
    glAttachShader(prog, sh);
    glLinkProgram(prog);
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) { char log[1024]; glGetProgramInfoLog(prog, 1024, nullptr, log);
        std::cerr << "compute link error (" << path << "):\n" << log << std::endl; }
    glDeleteShader(sh);
    return prog;
}

void GpuRadixSorter::init(const std::vector<glm::vec3>& positions) {
    m_count    = (GLuint)positions.size();
    m_tileSize = kWorkGroup * 4;
    m_numTiles = (m_count + m_tileSize - 1) / m_tileSize;

    std::vector<glm::vec4> p4(m_count);
    for (GLuint i = 0; i < m_count; ++i) p4[i] = glm::vec4(positions[i], 1.0f);

    auto makeBuf = [](GLuint& id, GLsizeiptr bytes, const void* data) {
        glGenBuffers(1, &id);
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, id);
        glBufferData(GL_SHADER_STORAGE_BUFFER, bytes, data, GL_DYNAMIC_DRAW);
    };

    makeBuf(m_posBuf,    (GLsizeiptr)m_count * sizeof(glm::vec4), p4.data());
    makeBuf(m_keyBuf[0], (GLsizeiptr)m_count * sizeof(GLuint), nullptr);
    makeBuf(m_keyBuf[1], (GLsizeiptr)m_count * sizeof(GLuint), nullptr);
    makeBuf(m_valBuf[0], (GLsizeiptr)m_count * sizeof(GLuint), nullptr);
    makeBuf(m_valBuf[1], (GLsizeiptr)m_count * sizeof(GLuint), nullptr);
    makeBuf(m_tileHist,  (GLsizeiptr)m_numTiles * kBinCount * sizeof(GLuint), nullptr);
    makeBuf(m_offsets,   (GLsizeiptr)m_numTiles * kBinCount * sizeof(GLuint), nullptr);

    m_progDepth   = compileComputeProgram("compute_depth.comp");
    m_progHist    = compileComputeProgram("radix_histogram.comp");
    m_progScan    = compileComputeProgram("radix_scan.comp");
    m_progScatter = compileComputeProgram("radix_scatter.comp");

    glGenQueries(2, m_timer);
}

void GpuRadixSorter::pollTimer() {
    for (int q = 0; q < 2; ++q) {
        if (!m_timerInFlight[q]) continue;
        GLint ready = 0;
        glGetQueryObjectiv(m_timer[q], GL_QUERY_RESULT_AVAILABLE, &ready);
        if (ready) {
            GLuint64 ns = 0;
            glGetQueryObjectui64v(m_timer[q], GL_QUERY_RESULT, &ns);
            m_lastSortMs = (double)ns / 1.0e6;
            m_timerInFlight[q] = false;
        }
    }
}

void GpuRadixSorter::dispatchDepth(const glm::mat4& view) {
    const GLuint groupsElems = (m_count + kWorkGroup - 1) / kWorkGroup;
    glUseProgram(m_progDepth);
    glUniformMatrix4fv(glGetUniformLocation(m_progDepth, "uView"), 1, GL_FALSE, glm::value_ptr(view));
    glUniform1ui(glGetUniformLocation(m_progDepth, "uCount"), m_count);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, m_posBuf);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, m_keyBuf[0]);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, m_valBuf[0]);
    glDispatchCompute(groupsElems, 1, 1);
    glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
}

void GpuRadixSorter::dispatchHistogram(int in, unsigned shift) {
    glUseProgram(m_progHist);
    glUniform1ui(glGetUniformLocation(m_progHist, "uCount"), m_count);
    glUniform1ui(glGetUniformLocation(m_progHist, "uShift"), shift);
    glUniform1ui(glGetUniformLocation(m_progHist, "uTileSize"), m_tileSize);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, m_keyBuf[in]);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, m_tileHist);
    glDispatchCompute(m_numTiles, 1, 1);
    glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
}

void GpuRadixSorter::dispatchScan() {
    glUseProgram(m_progScan);
    glUniform1ui(glGetUniformLocation(m_progScan, "uNumTiles"), m_numTiles);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, m_tileHist);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 5, m_offsets);
    glDispatchCompute(1, 1, 1);
    glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
}

void GpuRadixSorter::dispatchScatter(int in, int out, unsigned shift) {
    glUseProgram(m_progScatter);
    glUniform1ui(glGetUniformLocation(m_progScatter, "uCount"), m_count);
    glUniform1ui(glGetUniformLocation(m_progScatter, "uShift"), shift);
    glUniform1ui(glGetUniformLocation(m_progScatter, "uTileSize"), m_tileSize);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, m_keyBuf[in]);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, m_valBuf[in]);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 3, m_keyBuf[out]);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 6, m_valBuf[out]);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 5, m_offsets);
    glDispatchCompute(m_numTiles, 1, 1);
    glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
}

void GpuRadixSorter::sort(const glm::mat4& view) {
    pollTimer();
    m_dispatchCount = 1 + kDigits * 3;
    m_uploadBytes   = sizeof(glm::mat4);

    int tw = m_timerWrite;
    bool timing = !m_timerInFlight[tw];
    if (timing) glBeginQuery(GL_TIME_ELAPSED, m_timer[tw]);

    dispatchDepth(view);
    int in = 0, out = 1;
    for (int d = 0; d < kDigits; ++d) {
        unsigned shift = (unsigned)d * 8u;
        dispatchHistogram(in, shift);
        dispatchScan();
        dispatchScatter(in, out, shift);
        std::swap(in, out);
    }
    m_resultBuf = in;

    if (timing) {
        glEndQuery(GL_TIME_ELAPSED);
        m_timerInFlight[tw] = true;
        m_timerWrite = 1 - tw;
    }

    glMemoryBarrier(GL_ELEMENT_ARRAY_BARRIER_BIT);
}

void GpuRadixSorter::profile(const glm::mat4& view, int iters) {
    if (iters < 1) iters = 1;

    GLuint q = 0;
    glGenQueries(1, &q);

    auto measure = [&](auto&& fn) -> double {
        glBeginQuery(GL_TIME_ELAPSED, q);
        fn();
        glEndQuery(GL_TIME_ELAPSED);
        GLuint64 ns = 0;
        glGetQueryObjectui64v(q, GL_QUERY_RESULT, &ns);
        return (double)ns / 1.0e6;
    };

    double tDepth = 0, tHist = 0, tScan = 0, tScatter = 0;
    for (int it = 0; it < iters; ++it) {
        tDepth += measure([&] { dispatchDepth(view); });
        int in = 0, out = 1;
        for (int d = 0; d < kDigits; ++d) {
            unsigned shift = (unsigned)d * 8u;
            tHist    += measure([&] { dispatchHistogram(in, shift); });
            tScan    += measure([&] { dispatchScan(); });
            tScatter += measure([&] { dispatchScatter(in, out, shift); });
            std::swap(in, out);
        }
        m_resultBuf = in;
    }
    glDeleteQueries(1, &q);

    const double inv = 1.0 / iters;
    tDepth *= inv; tHist *= inv; tScan *= inv; tScatter *= inv;
    const double total = tDepth + tHist + tScan + tScatter;

    printf("[profile] N=%u  tiles=%u  iters=%d  (avg ms per full sort)\n", m_count, m_numTiles, iters);
    printf("          depth %.3f | histogram %.3f | scan %.3f | scatter %.3f | total %.3f ms\n",
        tDepth, tHist, tScan, tScatter, total);
    if (total > 0.0)
        printf("          share: depth %.0f%% | histogram %.0f%% | scan %.0f%% | scatter %.0f%%\n",
            100 * tDepth / total, 100 * tHist / total, 100 * tScan / total, 100 * tScatter / total);
    fflush(stdout);
}

bool GpuRadixSorter::verifyAgainstCPU(const glm::mat4& view) const {
    std::vector<GLuint> gpu(m_count);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_valBuf[m_resultBuf]);
    glGetBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, (GLsizeiptr)m_count * sizeof(GLuint), gpu.data());

    std::vector<GLuint> ref(m_count);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_posBuf);
    std::vector<glm::vec4> pos(m_count);
    glGetBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, (GLsizeiptr)m_count * sizeof(glm::vec4), pos.data());
    std::vector<std::pair<float, GLuint>> di(m_count);
    for (GLuint i = 0; i < m_count; ++i)
        di[i] = { (view * glm::vec4(glm::vec3(pos[i]), 1.0f)).z, i };
    std::stable_sort(di.begin(), di.end(),
        [](const auto& a, const auto& b) { return a.first < b.first; });
    for (GLuint i = 0; i < m_count; ++i) ref[i] = di[i].second;

    GLuint mism = 0;
    for (GLuint i = 0; i < m_count; ++i) if (gpu[i] != ref[i]) ++mism;
    std::cout << "[radix verify] mismatches=" << mism << " / " << m_count << std::endl;
    return mism == 0;
}
