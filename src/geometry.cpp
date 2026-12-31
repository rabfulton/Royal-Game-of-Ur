#include "geometry.h"

#include <QDataStream>
#include <QFile>
#include <QVector3D>

void SetGeometry::setAsset(const QString &name)
{
    QFile file(":/models/" + name + ".bin");
    if (!file.open(QIODevice::ReadOnly))
        qFatal("Missing bundled mesh %s", qPrintable(name));

    m_asset = name;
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
}
