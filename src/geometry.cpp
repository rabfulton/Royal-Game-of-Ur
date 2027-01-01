#include "geometry.h"

#include <QDataStream>
#include <QFile>
#include <QVector3D>

#include <array>
#include <cstring>
#include <vector>

void SetGeometry::setAsset(const QString &name)
{
    if (name == m_asset)
        return;
    m_asset = name;
    if (name.isEmpty()) {
        clear();
        update();
        emit assetChanged();
        return;
    }
    QFile file(":/models/" + name + ".bin");
    if (!file.open(QIODevice::ReadOnly))
        qFatal("Missing bundled mesh %s", qPrintable(name));

    QDataStream input(&file);
    input.setByteOrder(QDataStream::LittleEndian);
    input.setFloatingPointPrecision(QDataStream::SinglePrecision);
    QVector3D low, high;
    quint32 bytes, groups;
    input >> low >> high >> bytes >> groups;

    clear();
    setPrimitiveType(PrimitiveType::Triangles);
    setStride(14 * sizeof(float));
    setBounds(low, high);
    addAttribute(Attribute::PositionSemantic, 0, Attribute::F32Type);
    addAttribute(Attribute::NormalSemantic, 3 * sizeof(float), Attribute::F32Type);
    addAttribute(Attribute::TexCoordSemantic, 6 * sizeof(float), Attribute::F32Type);
    addAttribute(Attribute::TangentSemantic, 8 * sizeof(float), Attribute::F32Type);
    addAttribute(Attribute::BinormalSemantic, 11 * sizeof(float), Attribute::F32Type);
    addAttribute(Attribute::IndexSemantic, 0, Attribute::U32Type);

    int offset = 0;
    for (quint32 i = 0; i < groups; ++i) {
        quint32 count;
        input >> count;
        addSubset(offset, count, low, high);
        offset += count;
    }
    setVertexData(file.read(bytes));
    setIndexData(file.readAll());
    if (input.status() != QDataStream::Ok || vertexData().size() != bytes
        || indexData().size() != offset * 4 || !offset)
        qFatal("Incomplete mesh %s", qPrintable(name));
    update();
    emit assetChanged();
}

BoardShadowGeometry::BoardShadowGeometry(QQuick3DObject *parent)
    : QQuick3DGeometry(parent)
{
    struct Vertex {
        float px, py, pz;
        float nx, ny, nz;
    };
    struct Box {
        float x0, y0, z0;
        float x1, y1, z1;
    };

    // Three overlapping blocks matching the 4x3 house, 2x1 bridge and 2x3 house,
    // inset cleanly inside the timber/bitumen chamfers so the hull never pokes through.
    constexpr std::array<Box, 3> blocks{{
        {-149.50f, 0.10f, -54.00f,  -1.50f, 22.85f, 54.00f},
        {  -1.70f, 0.10f, -27.50f,  72.70f, 22.85f, 27.50f},
        {  72.50f, 0.10f, -54.00f, 149.50f, 22.85f, 54.00f},
    }};

    std::vector<Vertex> vertices;
    std::vector<quint16> indices;
    vertices.reserve(blocks.size() * 24);
    indices.reserve(blocks.size() * 36);

    auto addQuad = [&](const QVector3D &a, const QVector3D &b,
                       const QVector3D &c, const QVector3D &d,
                       const QVector3D &n) {
        const auto base = static_cast<quint16>(vertices.size());
        for (const QVector3D &p : {a, b, c, d})
            vertices.push_back({p.x(), p.y(), p.z(), n.x(), n.y(), n.z()});
        indices.insert(indices.end(), {
            base, static_cast<quint16>(base + 1), static_cast<quint16>(base + 2),
            base, static_cast<quint16>(base + 2), static_cast<quint16>(base + 3),
        });
    };

    for (const Box &b : blocks) {
        // Outward CCW faces (+Y, -Y, +Z, -Z, +X, -X).
        addQuad({b.x0, b.y1, b.z1}, {b.x1, b.y1, b.z1}, {b.x1, b.y1, b.z0}, {b.x0, b.y1, b.z0}, {0, 1, 0});
        addQuad({b.x0, b.y0, b.z0}, {b.x1, b.y0, b.z0}, {b.x1, b.y0, b.z1}, {b.x0, b.y0, b.z1}, {0, -1, 0});
        addQuad({b.x0, b.y0, b.z1}, {b.x1, b.y0, b.z1}, {b.x1, b.y1, b.z1}, {b.x0, b.y1, b.z1}, {0, 0, 1});
        addQuad({b.x1, b.y0, b.z0}, {b.x0, b.y0, b.z0}, {b.x0, b.y1, b.z0}, {b.x1, b.y1, b.z0}, {0, 0, -1});
        addQuad({b.x1, b.y0, b.z1}, {b.x1, b.y0, b.z0}, {b.x1, b.y1, b.z0}, {b.x1, b.y1, b.z1}, {1, 0, 0});
        addQuad({b.x0, b.y0, b.z0}, {b.x0, b.y0, b.z1}, {b.x0, b.y1, b.z1}, {b.x0, b.y1, b.z0}, {-1, 0, 0});
    }

    const QVector3D low{-149.50f, 0.10f, -54.00f};
    const QVector3D high{149.50f, 22.85f, 54.00f};
    QByteArray vbuf(static_cast<qsizetype>(vertices.size() * sizeof(Vertex)), Qt::Uninitialized);
    std::memcpy(vbuf.data(), vertices.data(), static_cast<size_t>(vbuf.size()));
    QByteArray ibuf(static_cast<qsizetype>(indices.size() * sizeof(quint16)), Qt::Uninitialized);
    std::memcpy(ibuf.data(), indices.data(), static_cast<size_t>(ibuf.size()));

    clear();
    setPrimitiveType(PrimitiveType::Triangles);
    setStride(sizeof(Vertex));
    setBounds(low, high);
    addAttribute(Attribute::PositionSemantic, 0, Attribute::F32Type);
    addAttribute(Attribute::NormalSemantic, 3 * sizeof(float), Attribute::F32Type);
    addAttribute(Attribute::IndexSemantic, 0, Attribute::U16Type);
    addSubset(0, static_cast<int>(indices.size()), low, high);
    setVertexData(vbuf);
    setIndexData(ibuf);
}
