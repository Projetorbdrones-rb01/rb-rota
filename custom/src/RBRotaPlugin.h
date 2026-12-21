#pragma once

#include <QtQml/QQmlAbstractUrlInterceptor>

#include "QGCCorePlugin.h"

/// Troca qualquer recurso qrc:/x pelo equivalente em qrc:/Custom/x, quando existir.
class RBRotaRecursos : public QQmlAbstractUrlInterceptor
{
public:
    QUrl intercept(const QUrl &url, DataType type) final;
};

/// Personalizacao da RB Drones: cores, logos e padroes.
/// Nenhuma funcao do aplicativo base e escondida ou desligada aqui.
class RBRotaPlugin : public QGCCorePlugin
{
    Q_OBJECT

public:
    explicit RBRotaPlugin(QObject *parent = nullptr);

    static QGCCorePlugin *instance();

    void adjustSettingMetaData(const QString &settingsGroup, FactMetaData &metaData, bool &userVisible) final;
    void paletteOverride(const QString &colorName, QGCPalette::PaletteColorInfo_t &colorInfo) final;
    QString stableDownloadLocation() const final;
    QQmlApplicationEngine *createQmlApplicationEngine(QObject *parent) final;
    void destroyQmlApplicationEngine(QQmlApplicationEngine *qmlEngine) final;

private:
    QQmlApplicationEngine *_engine = nullptr;
    RBRotaRecursos _recursos;
};
