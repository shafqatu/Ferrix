// Offline SDF ray marcher with photon-mapped caustics, volume glow,
// adaptive anti-aliasing and filmic post-processing.
#pragma once
#include "scene.h"
#include <atomic>
#include <string>

namespace wr {

struct Image {
    int w = 0, h = 0;
    std::vector<V3> px;
};

struct RenderOpts {
    int width = 960, height = 600;
    int region[4] = {0, 0, 0, 0}; // x y w h inside the full frame (0 = whole frame)
    int sppMin = -1, sppMax = -1;
    double photonScale = 1.0;
    float causticResScale = 1.f;
    int threads = 0;
    bool verbose = true;
};

class Renderer {
public:
    Renderer(const Scene &s, const RenderOpts &o);
    void prepare();
    Image render();
    // HDR -> 8-bit sRGB (RGB triplets). fullW/fullH/x0/y0 position a region in the full frame.
    static std::vector<uint8_t> post(const Scene &s, const Image &hdr, int fullW, int fullH, int x0, int y0);

private:
    struct PathCtx {
        uint32_t rs;
        float lam;
        bool disp;
        float next() {
            rs = rs * 747796405u + 2891336453u;
            uint32_t w = ((rs >> ((rs >> 28u) + 4u)) ^ rs) * 277803737u;
            w = (w >> 22u) ^ w;
            return (w >> 8) * (1.f / 16777216.f);
        }
    };

    const Scene &S;
    RenderOpts O;
    int W, H;
    V3 cf, cr, cu;
    float tanHalf, aspect, pixCone, focus;
    V3 sh[9];
    bool anyDispersion = false;

    // caustic grid on the backdrop
    std::vector<V3> caus;
    int cw = 0, ch = 0;
    float cu0 = 0, cv0 = 0, ccell = 1;
    // volume grid
    std::vector<V3> vol;
    int vx = 0, vy = 0, vz = 0;
    V3 vlo;
    float vcell = 1;

    float sceneD(V3 p, int &id, bool exact = false) const;
    bool march(V3 o, V3 d, float tmax, float &t, int &id, float cone) const;
    bool marchInside(int id, V3 o, V3 d, float &t) const;
    V3 normal(int id, V3 p) const;
    V3 project(int id, V3 p, V3 n) const;
    float backdropT(V3 o, V3 d) const;
    V3 shadow(V3 p, const Light &L) const;
    float ao(V3 p, V3 n) const;
    V3 ambientAt(V3 n) const;
    V3 causticAt(V3 p) const;
    V3 volAt(V3 p) const;

    V3 radiance(V3 o, V3 d, int depth, PathCtx &pc, float cone);
    V3 shadeDiffuse(V3 p, V3 n, V3 alb, bool caustic);
    V3 shadeDielectric(int id, const Material &m, V3 p, V3 d, V3 n, int depth, PathCtx &pc);
    V3 inside(int id, const Material &m, V3 p, V3 d, float ior, int depth, PathCtx &pc);
    V3 volInscatter(V3 p, V3 d, float len, const Material &m, PathCtx &pc) const;
    V3 roughNormal(V3 n, float r, PathCtx &pc) const;

    void photonPass();
    V3 samplePixel(int x, int y, int s);
};

V3 wavelengthWeight(float lam);
bool writePFM(const std::string &path, const Image &img);
bool readPFM(const std::string &path, Image &img);

} // namespace wr
