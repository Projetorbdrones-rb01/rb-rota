#include "RBRotaPlugin.h"

#include <QtCore/QApplicationStatic>
#include <QtCore/QFile>
#include <QtCore/QHash>
#include <QtCore/QStandardPaths>
#include <QtQml/QQmlApplicationEngine>

#include "AppSettings.h"
#include "FactMetaData.h"
#include "QGCMAVLink.h"
#include "RBCaptura.h"
#include "RBConfig.h"
#include "RBRegistro.h"

Q_APPLICATION_STATIC(RBRotaPlugin, _rbRotaPlugin);

namespace {

struct Cor
{
    const char *claroInativo;
    const char *claroAtivo;
    const char *escuroInativo;
    const char *escuroAtivo;
};

// Cores do logo: azul #253362 e verde-limao #BDD016.
// Alertas, estados (verde/laranja/vermelho) e linhas do mapa ficam com as cores
// originais de proposito: elas indicam situacao de voo e precisam ser inconfundiveis.
const QHash<QString, Cor> &cores()
{
    static const QHash<QString, Cor> tabela = {
        {QStringLiteral("window"),              {"#ffffff", "#ffffff", "#18213f", "#18213f"}},
        {QStringLiteral("windowTransparent"),   {"#ccffffff", "#ccffffff", "#cc18213f", "#cc18213f"}},
        {QStringLiteral("windowShadeLight"),    {"#a3adcb", "#8f9bc0", "#46558c", "#46558c"}},
        {QStringLiteral("windowShade"),         {"#e6e9f3", "#e6e9f3", "#253362", "#253362"}},
        {QStringLiteral("windowShadeDark"),     {"#ccd2e6", "#ccd2e6", "#1e2950", "#1e2950"}},
        {QStringLiteral("text"),                {"#8d93a8", "#18213f", "#8d97bd", "#ffffff"}},
        {QStringLiteral("button"),              {"#ffffff", "#ffffff", "#2b3868", "#374782"}},
        {QStringLiteral("buttonBorder"),        {"#a3adcb", "#253362", "#46558c", "#7e8cc0"}},
        {QStringLiteral("buttonText"),          {"#8d93a8", "#18213f", "#8d97bd", "#ffffff"}},
        {QStringLiteral("buttonHighlight"),     {"#dfe3ef", "#253362", "#46558c", "#bdd016"}},
        {QStringLiteral("buttonHighlightText"), {"#4a5270", "#ffffff", "#c3cae3", "#18213f"}},
        {QStringLiteral("primaryButton"),       {"#dfe3ef", "#bdd016", "#46558c", "#bdd016"}},
        {QStringLiteral("primaryButtonText"),   {"#4a5270", "#18213f", "#c3cae3", "#18213f"}},
        {QStringLiteral("missionItemEditor"),   {"#a3adcb", "#eef3c4", "#46558c", "#374782"}},
        {QStringLiteral("toolStripHoverColor"), {"#a3adcb", "#8f9bc0", "#46558c", "#46558c"}},
        {QStringLiteral("toolbarBackground"),   {"#00ffffff", "#00ffffff", "#0018213f", "#0018213f"}},
        {QStringLiteral("groupBorder"),         {"#ccd2e6", "#253362", "#46558c", "#5a6aa3"}},
        {QStringLiteral("brandingPurple"),      {"#253362", "#253362", "#253362", "#253362"}},
        {QStringLiteral("brandingBlue"),        {"#bdd016", "#bdd016", "#bdd016", "#bdd016"}},
    };
    return tabela;
}

} // namespace

QUrl RBRotaRecursos::intercept(const QUrl &url, DataType type)
{
    if (((type == QmlFile) || (type == UrlString)) && (url.scheme() == QStringLiteral("qrc"))) {
        const QString caminho = QStringLiteral("/Custom") + url.path();
        if (QFile::exists(QStringLiteral(":") + caminho)) {
            QUrl proprio(url);
            proprio.setPath(caminho);
            return proprio;
        }
    }
    return url;
}

RBRotaPlugin::RBRotaPlugin(QObject *parent)
    : QGCCorePlugin(parent)
{
}

QGCCorePlugin *RBRotaPlugin::instance()
{
    return _rbRotaPlugin();
}

void RBRotaPlugin::adjustSettingMetaData(const QString &settingsGroup, FactMetaData &metaData, bool &userVisible)
{
    QGCCorePlugin::adjustSettingMetaData(settingsGroup, metaData, userVisible);

    // Missoes criadas sem drone conectado comecam como ArduPilot (padrao da SIYI N7).
    // A opcao continua visivel e pode ser trocada para PX4 nas configuracoes.
    if ((settingsGroup == AppSettings::settingsGroup) &&
        (metaData.name() == AppSettings::offlineEditingFirmwareClassName)) {
        metaData.setRawDefaultValue(QGCMAVLink::FirmwareClassArduPilot);
    }
}

void RBRotaPlugin::paletteOverride(const QString &colorName, QGCPalette::PaletteColorInfo_t &colorInfo)
{
    const auto cor = cores().constFind(colorName);
    if (cor == cores().constEnd()) {
        return;
    }
    colorInfo[QGCPalette::Light][QGCPalette::ColorGroupDisabled] = QColor(QLatin1String(cor->claroInativo));
    colorInfo[QGCPalette::Light][QGCPalette::ColorGroupEnabled] = QColor(QLatin1String(cor->claroAtivo));
    colorInfo[QGCPalette::Dark][QGCPalette::ColorGroupDisabled] = QColor(QLatin1String(cor->escuroInativo));
    colorInfo[QGCPalette::Dark][QGCPalette::ColorGroupEnabled] = QColor(QLatin1String(cor->escuroAtivo));
}

QString RBRotaPlugin::stableDownloadLocation() const
{
    return QStringLiteral("RB Drones");
}

QQmlApplicationEngine *RBRotaPlugin::createQmlApplicationEngine(QObject *parent)
{
    if (!_registro) {
        _registro = new RBRegistro(QString::fromLatin1(RBConfig::kEndereco), QString::fromLatin1(RBConfig::kChavePublica),
                                   QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/registro"),
                                   this);
        (void) qmlRegisterSingletonInstance("RBRota", 1, 0, "Registro", _registro);
        (void) qmlRegisterType(QUrl(QStringLiteral("qrc:/rb/AvisoRegistro.qml")), "RBRota", 1, 0, "AvisoRegistro");
        (void) qmlRegisterType(QUrl(QStringLiteral("qrc:/rb/EntrarRBRota.qml")), "RBRota", 1, 0, "EntrarRBRota");
        _captura = new RBCaptura(_registro, this);
        _captura->inicia();
    }

    _engine = QGCCorePlugin::createQmlApplicationEngine(parent);
    _engine->addUrlInterceptor(&_recursos);
    return _engine;
}

void RBRotaPlugin::destroyQmlApplicationEngine(QQmlApplicationEngine *qmlEngine)
{
    if (qmlEngine && (qmlEngine == _engine)) {
        _engine->removeUrlInterceptor(&_recursos);
        _engine = nullptr;
    }
    QGCCorePlugin::destroyQmlApplicationEngine(qmlEngine);
}

QList<int> RBRotaPlugin::firstRunPromptCustomIds()
{
    // So aparece quando ninguem esta logado neste aparelho.
    if (_registro && !_registro->logado()) {
        return {kPromptEntrar};
    }
    return {};
}

QString RBRotaPlugin::firstRunPromptResource(int id) const
{
    if (id == kPromptEntrar) {
        return QStringLiteral("qrc:/rb/EntrarRBRota.qml");
    }
    return QGCCorePlugin::firstRunPromptResource(id);
}
