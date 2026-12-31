#pragma once

#include <QQuick3DGeometry>

// Only reads the two build-time resources produced by tools/pack_models.py.
class SetGeometry : public QQuick3DGeometry
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString asset WRITE setAsset READ asset REQUIRED FINAL)

public:
    QString asset() const { return m_asset; }
    void setAsset(const QString &name);

private:
    QString m_asset;
};
