#pragma once
#include <GL/glew.h>
#include <glm.hpp>
#include <vector>

class GpuRadixSorter {
public:
    void init(const std::vector<glm::vec3>& positions);
    void sort(const glm::mat4& view);

    GLuint sortedIndexBuffer() const { return m_valBuf[m_resultBuf]; }
    GLuint count()             const { return m_count; }

    double   lastSortMs()     const { return m_lastSortMs; }
    unsigned dispatchCount()  const { return m_dispatchCount; }
    size_t   uploadBytes()    const { return m_uploadBytes; }

    bool verifyAgainstCPU(const glm::mat4& view) const;
    void profile(const glm::mat4& view, int iters = 20);

private:
    GLuint compileComputeProgram(const char* path);
    void   pollTimer();

    void dispatchDepth(const glm::mat4& view);
    void dispatchHistogram(int in, unsigned shift);
    void dispatchScan();
    void dispatchScatter(int in, int out, unsigned shift);

    GLuint m_count = 0;
    GLuint m_numTiles = 0;
    GLuint m_tileSize = 0;

    GLuint m_progDepth = 0, m_progHist = 0, m_progScan = 0, m_progScatter = 0;

    GLuint m_posBuf = 0;
    GLuint m_keyBuf[2] = { 0, 0 };
    GLuint m_valBuf[2] = { 0, 0 };
    GLuint m_tileHist = 0;
    GLuint m_offsets  = 0;
    int    m_resultBuf = 0;

    GLuint m_timer[2] = { 0, 0 };
    int    m_timerWrite = 0;
    bool   m_timerInFlight[2] = { false, false };

    double   m_lastSortMs    = 0.0;
    unsigned m_dispatchCount = 0;
    size_t   m_uploadBytes   = 0;
};
