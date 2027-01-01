#pragma once

#include <QQuick3DGeometry>

// Reads the static mesh resources produced by tools/pack_models.py.
class SetGeometry : public QQuick3DGeometry
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString asset WRITE setAsset READ asset NOTIFY assetChanged FINAL)

public:
    QString asset() const { return m_asset; }
    void setAsset(const QString &name);

signals:
    void assetChanged();

private:
    QString m_asset;
};

// 36-triangle H-shaped hull inset strictly inside the detailed Ur board so
// shadow maps occlude the table, grooves, counters and dice without drawing
// the 104k-triangle inlay mesh in every shadow pass.
class BoardShadowGeometry : public QQuick3DGeometry
{
    Q_OBJECT
    QML_ELEMENT

public:
    explicit BoardShadowGeometry(QQuick3DObject *parent = nullptr);
};
