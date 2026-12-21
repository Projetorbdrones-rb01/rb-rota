#pragma once

#include <QtQml/QQmlAbstractUrlInterceptor>

#include "QGCCorePlugin.h"

class RBCaptura;
class RBRegistro;

/// Troca qualquer recurso qrc:/x pelo equivalente em qrc:/Custom/x, quando existir.
class RBRotaRecursos : public QQmlAbstractUrlInterceptor
{
public:
    QUrl intercept(const QUrl &url, DataType type) final;
};

/// Personalizacao da RB Drones: cores, logos e padroes.
/// Tambem liga o login da equipe e o registro interno de uso.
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
    QList<int> firstRunPromptCustomIds() final;
    QString firstRunPromptResource(int id) const final;

private:
    static constexpr int kPromptEntrar = 10100;

    RBRegistro *_registro = nullptr;
    RBCaptura *_captura = nullptr;
    QQmlApplicationEngine *_engine = nullptr;
    RBRotaRecursos _recursos;
};
