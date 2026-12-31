#include "geometry.h"

#include <QVector3D>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

void check(bool condition, const char *message)
{
    if (!condition) {
        std::fprintf(stderr, "FAILED: %s\n", message);
        std::exit(1);
    }
}

struct ShadowVertex {
    float px, py, pz;
    float nx, ny, nz;
};

bool insideBoardHull(const QVector3D &p)
{
    if (p.y() <= 0.0f || p.y() >= 23.0f)
        return false;
    const bool inLeft = p.x() >= -149.65f && p.x() <= -1.35f && std::abs(p.z()) <= 54.15f;
    const bool inBridge = p.x() >= -2.00f && p.x() <= 73.00f && std::abs(p.z()) <= 27.65f;
    const bool inRight = p.x() >= 72.35f && p.x() <= 149.65f && std::abs(p.z()) <= 54.15f;
    return inLeft || inBridge || inRight;
}

} // namespace

int main()
{
    BoardShadowGeometry geo;
    check(geo.primitiveType() == QQuick3DGeometry::PrimitiveType::Triangles,
          "BoardShadowGeometry uses triangle primitives");
    check(geo.stride() == static_cast<int>(sizeof(ShadowVertex)),
          "BoardShadowGeometry stride matches position + normal");
    check(geo.subsetCount() == 1, "BoardShadowGeometry draws in a single subset");

    const QByteArray vdata = geo.vertexData();
    const QByteArray idata = geo.indexData();
    check(vdata.size() == 72 * static_cast<qsizetype>(sizeof(ShadowVertex)),
          "BoardShadowGeometry has 72 vertices (3 boxes x 6 faces x 4 corners)");
    check(idata.size() == 108 * static_cast<qsizetype>(sizeof(quint16)),
          "BoardShadowGeometry has 108 indices (36 triangles)");

    const auto *verts = reinterpret_cast<const ShadowVertex *>(vdata.constData());
    const auto *idxs = reinterpret_cast<const quint16 *>(idata.constData());

    for (int i = 0; i < 72; ++i) {
        const QVector3D pos(verts[i].px, verts[i].py, verts[i].pz);
        const QVector3D nrm(verts[i].nx, verts[i].ny, verts[i].nz);
        check(insideBoardHull(pos), "Every shadow hull vertex lies strictly inside the opaque board");
        check(std::abs(nrm.length() - 1.0f) < 1e-4f, "Every vertex normal is unit length");
        check(pos.x() >= geo.boundsMin().x() - 1e-4f && pos.x() <= geo.boundsMax().x() + 1e-4f
                  && pos.y() >= geo.boundsMin().y() - 1e-4f && pos.y() <= geo.boundsMax().y() + 1e-4f
                  && pos.z() >= geo.boundsMin().z() - 1e-4f && pos.z() <= geo.boundsMax().z() + 1e-4f,
              "Every vertex lies inside declared bounds");
    }

    for (int t = 0; t < 36; ++t) {
        const quint16 i0 = idxs[t * 3 + 0];
        const quint16 i1 = idxs[t * 3 + 1];
        const quint16 i2 = idxs[t * 3 + 2];
        check(i0 < 72 && i1 < 72 && i2 < 72, "Triangle indices are in range");
        const QVector3D p0(verts[i0].px, verts[i0].py, verts[i0].pz);
        const QVector3D p1(verts[i1].px, verts[i1].py, verts[i1].pz);
        const QVector3D p2(verts[i2].px, verts[i2].py, verts[i2].pz);
        const QVector3D n0(verts[i0].nx, verts[i0].ny, verts[i0].nz);
        const QVector3D cross = QVector3D::crossProduct(p1 - p0, p2 - p0);
        check(QVector3D::dotProduct(cross, n0) > 1.0f,
              "Every shadow hull triangle has positive area and outward CCW winding");
    }

    return 0;
}
