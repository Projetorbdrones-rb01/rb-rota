#include "RBCaptura.h"

#include <algorithm>
#include <cmath>

#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QSettings>
#include <QtCore/QUuid>

#include "AppSettings.h"
#include "Fact.h"
#include "GeoFenceManager.h"
#include "LinkInterface.h"
#include "MissionItem.h"
#include "MissionManager.h"
#include "MultiVehicleManager.h"
#include "ParameterManager.h"
#include "QGCFenceCircle.h"
#include "QGCFencePolygon.h"
#include "RBRegistro.h"
#include "SettingsManager.h"
#include "Vehicle.h"
#include "VehicleLinkManager.h"

namespace {

constexpr int kMaxPontos = 3000;
constexpr int kEsperaParametrosMs = 8000;
constexpr int kEsperaConexaoMs = 20000;
constexpr int kProcuraLogsMs = 60000;
constexpr int kArquivoParadoS = 45;
const QString kChaveLogs = QStringLiteral("RBRota/logsNaFila");

// So comandos que alguem da equipe entende e que mudam algo no drone.
// Os pedidos automaticos de telemetria do aplicativo ficam de fora.
const QHash<int, QString> &comandos()
{
    static const QHash<int, QString> tabela = {
        {20, QStringLiteral("Retornar à base")},
        {21, QStringLiteral("Pousar")},
        {22, QStringLiteral("Decolar")},
        {34, QStringLiteral("Orbitar ponto")},
        {84, QStringLiteral("Decolar (VTOL)")},
        {176, QStringLiteral("Trocar modo de voo")},
        {178, QStringLiteral("Mudar velocidade")},
        {179, QStringLiteral("Definir base")},
        {181, QStringLiteral("Acionar relé")},
        {183, QStringLiteral("Acionar servo")},
        {185, QStringLiteral("Encerrar voo (emergência)")},
        {192, QStringLiteral("Ir para ponto")},
        {193, QStringLiteral("Pausar ou continuar")},
        {207, QStringLiteral("Ligar ou desligar cerca")},
        {209, QStringLiteral("Testar motor")},
        {211, QStringLiteral("Acionar garra")},
        {241, QStringLiteral("Calibrar sensores")},
        {245, QStringLiteral("Salvar ou restaurar parâmetros")},
        {246, QStringLiteral("Reiniciar ou desligar controladora")},
        {300, QStringLiteral("Iniciar missão")},
        {400, QStringLiteral("Armar ou desarmar")},
        {42006, QStringLiteral("Calibrar bússola pela direção")},
        {42424, QStringLiteral("Iniciar calibração da bússola")},
        {42425, QStringLiteral("Aceitar calibração da bússola")},
        {42426, QStringLiteral("Cancelar calibração da bússola")},
    };
    return tabela;
}

double arredonda(double valor, int casas)
{
    const double escala = std::pow(10.0, casas);
    return std::round(valor * escala) / escala;
}

QJsonValue numero(double valor, int casas)
{
    return std::isfinite(valor) ? QJsonValue(arredonda(valor, casas)) : QJsonValue(QJsonValue::Null);
}

QJsonArray ponto(const QGeoCoordinate &posicao)
{
    return {numero(posicao.latitude(), 7), numero(posicao.longitude(), 7)};
}

bool posicaoUtil(const QGeoCoordinate &posicao)
{
    return posicao.isValid() && ((std::abs(posicao.latitude()) > 1e-6) || (std::abs(posicao.longitude()) > 1e-6));
}

} // namespace

RBCaptura::RBCaptura(RBRegistro *registro, QObject *parent)
    : QObject(parent)
    , _registro(registro)
{
}

void RBCaptura::inicia()
{
    MultiVehicleManager *const gerente = MultiVehicleManager::instance();
    (void) connect(gerente, &MultiVehicleManager::vehicleAdded, this, &RBCaptura::_droneConectado);
    (void) connect(gerente, &MultiVehicleManager::vehicleRemoved, this, &RBCaptura::_droneRemovido);

    (void) connect(&_relogioLogs, &QTimer::timeout, this, &RBCaptura::_procuraLogs);
    _relogioLogs.start(kProcuraLogsMs);

    if (_registro->logado()) {
        _registro->registrar(QStringLiteral("app_aberto"));
    }
}

QString RBCaptura::_nome(Vehicle *veiculo)
{
    QString nome = QStringLiteral("%1 %2 #%3")
                       .arg(veiculo->firmwareTypeString(), veiculo->vehicleTypeString())
                       .arg(veiculo->id());
    if (veiculo->vehicleUID() != 0) {
        nome += QStringLiteral(" [%1]").arg(veiculo->vehicleUIDStr());
    }
    return nome;
}

void RBCaptura::_droneConectado(Vehicle *veiculo)
{
    // Reproduzir um log antigo cria um drone de mentira: nao e voo.
    const SharedLinkInterfacePtr conexao = veiculo->vehicleLinkManager()->primaryLink().lock();
    if (conexao && conexao->isLogReplay()) {
        return;
    }

    Drone drone;
    drone.agrupador = new QTimer(veiculo);
    drone.agrupador->setSingleShot(true);
    drone.agrupador->setInterval(kEsperaParametrosMs);
    (void) connect(drone.agrupador, &QTimer::timeout, this, [this, veiculo]() { _descarregaParametros(veiculo); });
    _drones.insert(veiculo, drone);

    // Espera o drone se identificar (versao, numero de serie) antes de registrar a conexao.
    QTimer::singleShot(kEsperaConexaoMs, veiculo, [this, veiculo]() {
        if (_drones.contains(veiculo)) {
            _registro->registrar(QStringLiteral("drone_conectado"),
                                 {{QStringLiteral("firmware"), QStringLiteral("%1.%2.%3")
                                                                   .arg(veiculo->firmwareMajorVersion())
                                                                   .arg(veiculo->firmwareMinorVersion())
                                                                   .arg(veiculo->firmwarePatchVersion())}},
                                 _nome(veiculo));
        }
    });

    (void) connect(veiculo, &Vehicle::armedChanged, this, [this, veiculo](bool armado) { _armou(veiculo, armado); });
    (void) connect(veiculo, &Vehicle::coordinateChanged, this,
                   [this, veiculo](const QGeoCoordinate &posicao) { _moveu(veiculo, posicao); });
    (void) connect(veiculo, &Vehicle::flightModeChanged, this, [this, veiculo](const QString &modo) {
        const auto it = _drones.find(veiculo);
        if ((it != _drones.end()) && !it->vooId.isEmpty() && (it->modos.size() < 200)) {
            it->modos.append(QJsonArray{it->inicio.secsTo(QDateTime::currentDateTimeUtc()), modo});
        }
    });
    (void) connect(veiculo, &Vehicle::mavCommandResult, this,
                   [this, veiculo](int, int, int comando, int resultado, int) { _comando(veiculo, comando, resultado); });

    (void) connect(veiculo->missionManager(), &MissionManager::sendComplete, this, [this, veiculo](bool falhou) {
        if (!falhou) {
            _missaoEnviada(veiculo);
        }
    });
    (void) connect(veiculo->missionManager(), &MissionManager::removeAllComplete, this, [this, veiculo](bool falhou) {
        if (!falhou) {
            _registro->registrar(QStringLiteral("missao_apagada"), {}, _nome(veiculo));
        }
    });
    (void) connect(veiculo->geoFenceManager(), &GeoFenceManager::sendComplete, this, [this, veiculo](bool falhou) {
        if (!falhou) {
            _cercaEnviada(veiculo);
        }
    });

    ParameterManager *const parametros = veiculo->parameterManager();
    (void) connect(parametros, &ParameterManager::factAdded, this,
                   [this, veiculo](int componente, Fact *fato) { _observaParametro(veiculo, componente, fato); });
    const auto situacao = [this, veiculo](const QString &nome, const QString &texto) {
        const auto it = _drones.find(veiculo);
        if (it != _drones.end()) {
            const auto alteracao = it->alteracoes.find(nome);
            if (alteracao != it->alteracoes.end()) {
                alteracao->situacao = texto;
            }
        }
    };
    (void) connect(parametros, &ParameterManager::_paramSetSuccess, this,
                   [situacao](int, const QString &nome) { situacao(nome, QStringLiteral("confirmado")); });
    (void) connect(parametros, &ParameterManager::_paramSetFailure, this,
                   [situacao](int, const QString &nome) { situacao(nome, QStringLiteral("falhou")); });
}

void RBCaptura::_droneRemovido(Vehicle *veiculo)
{
    if (!_drones.contains(veiculo)) {
        return;
    }
    _descarregaParametros(veiculo);
    _encerraVoo(veiculo, true);
    _registro->registrar(QStringLiteral("drone_desconectado"), {}, _nome(veiculo));
    (void) _drones.remove(veiculo);
    (void) disconnect(veiculo, nullptr, this, nullptr);
}

// --- Voo --------------------------------------------------------------------

void RBCaptura::_armou(Vehicle *veiculo, bool armado)
{
    const auto it = _drones.find(veiculo);
    if (it == _drones.end()) {
        return;
    }
    if (!armado) {
        _encerraVoo(veiculo, false);
        return;
    }
    if (!it->vooId.isEmpty()) {
        return;
    }

    it->vooId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    it->inicio = QDateTime::currentDateTimeUtc();
    it->trajeto = {};
    it->ultima = {};
    it->distancia = 0;
    it->alturaMaxima = 0;
    it->ultimoPontoMs = 0;
    it->intervaloMs = 2000;
    it->modos = {QJsonArray{0, veiculo->flightMode()}};

    QJsonObject dados{{QStringLiteral("modo"), veiculo->flightMode()}};
    if (posicaoUtil(veiculo->coordinate())) {
        dados.insert(QStringLiteral("local"), ponto(veiculo->coordinate()));
    }
    _registro->registrar(QStringLiteral("voo_inicio"), dados, _nome(veiculo), it->vooId);
    _moveu(veiculo, veiculo->coordinate());
}

void RBCaptura::_moveu(Vehicle *veiculo, const QGeoCoordinate &posicao)
{
    const auto it = _drones.find(veiculo);
    if ((it == _drones.end()) || it->vooId.isEmpty() || !posicaoUtil(posicao)) {
        return;
    }

    const double altura = veiculo->altitudeRelative()->rawValue().toDouble();
    if (std::isfinite(altura)) {
        it->alturaMaxima = std::max(it->alturaMaxima, altura);
    }

    const qint64 agoraMs = it->inicio.msecsTo(QDateTime::currentDateTimeUtc());
    if (!it->trajeto.isEmpty() && ((agoraMs - it->ultimoPontoMs) < it->intervaloMs)) {
        return;
    }
    if (it->ultima.isValid()) {
        it->distancia += it->ultima.distanceTo(posicao);
    }
    it->ultima = QGeoCoordinate(posicao.latitude(), posicao.longitude());
    it->ultimoPontoMs = agoraMs;
    it->trajeto.append(QJsonArray{numero(posicao.latitude(), 7), numero(posicao.longitude(), 7), numero(altura, 1),
                                  static_cast<qint64>(agoraMs / 1000)});

    // Voo longo: guarda metade dos pontos e passa a amostrar mais devagar.
    if (it->trajeto.size() >= kMaxPontos) {
        QJsonArray metade;
        for (qsizetype i = 0; i < it->trajeto.size(); i += 2) {
            metade.append(it->trajeto.at(i));
        }
        it->trajeto = metade;
        it->intervaloMs *= 2;
    }
}

void RBCaptura::_encerraVoo(Vehicle *veiculo, bool conexaoPerdida)
{
    const auto it = _drones.find(veiculo);
    if ((it == _drones.end()) || it->vooId.isEmpty()) {
        return;
    }
    _registro->registrar(QStringLiteral("voo_fim"),
                         {
                             {QStringLiteral("inicio"), it->inicio.toString(Qt::ISODateWithMs)},
                             {QStringLiteral("duracao_s"), it->inicio.secsTo(QDateTime::currentDateTimeUtc())},
                             {QStringLiteral("distancia_m"), numero(it->distancia, 0)},
                             {QStringLiteral("altura_max_m"), numero(it->alturaMaxima, 1)},
                             {QStringLiteral("conexao_perdida"), conexaoPerdida},
                             {QStringLiteral("modos"), it->modos},
                             {QStringLiteral("trajeto"), it->trajeto},
                         },
                         _nome(veiculo), it->vooId);
    it->vooId.clear();
    it->trajeto = {};
    it->modos = {};
}

// --- Parametros -------------------------------------------------------------

void RBCaptura::_observaParametro(Vehicle *veiculo, int componente, Fact *fato)
{
    // vehicleUpdated: valor informado pelo drone. containerRawValueChanged: valor mudado pelo app.
    (void) connect(fato, &Fact::vehicleUpdated, this, [this, veiculo, componente, fato](const QVariant &valor) {
        const auto it = _drones.find(veiculo);
        if (it != _drones.end()) {
            it->confirmados.insert(QStringLiteral("%1/%2").arg(componente).arg(fato->name()), valor);
        }
    });
    (void) connect(fato, &Fact::containerRawValueChanged, this, [this, veiculo, componente, fato](const QVariant &valor) {
        const auto it = _drones.find(veiculo);
        if (it == _drones.end()) {
            return;
        }
        const auto anterior = it->alteracoes.find(fato->name());
        if (anterior != it->alteracoes.end()) {
            anterior->novo = valor;
            anterior->situacao = QStringLiteral("enviado");
        } else {
            const QVariant antigo = it->confirmados.value(QStringLiteral("%1/%2").arg(componente).arg(fato->name()));
            it->alteracoes.insert(fato->name(), {antigo, valor, fato->shortDescription().left(160), QStringLiteral("enviado")});
        }
        it->agrupador->start();
    });
}

void RBCaptura::_descarregaParametros(Vehicle *veiculo)
{
    const auto it = _drones.find(veiculo);
    if ((it == _drones.end()) || it->alteracoes.isEmpty()) {
        return;
    }
    QJsonArray lista;
    for (auto alteracao = it->alteracoes.cbegin(); alteracao != it->alteracoes.cend(); ++alteracao) {
        if (alteracao->antigo == alteracao->novo) {
            continue;
        }
        lista.append(QJsonObject{
            {QStringLiteral("nome"), alteracao.key()},
            {QStringLiteral("descricao"), alteracao->descricao},
            {QStringLiteral("antigo"), alteracao->antigo.toString()},
            {QStringLiteral("novo"), alteracao->novo.toString()},
            {QStringLiteral("situacao"), alteracao->situacao},
        });
    }
    it->alteracoes.clear();
    if (!lista.isEmpty()) {
        _registro->registrar(QStringLiteral("parametros_alterados"), {{QStringLiteral("lista"), lista}}, _nome(veiculo),
                             it->vooId);
    }
}

// --- Missao, cerca e comandos -----------------------------------------------

void RBCaptura::_missaoEnviada(Vehicle *veiculo)
{
    // Cada item: [comando, latitude, longitude, altura, param1, param2, param3, param4]
    QJsonArray itens;
    for (const MissionItem *item : veiculo->missionManager()->missionItems()) {
        const QGeoCoordinate posicao = item->coordinate();
        const bool temPosicao = posicaoUtil(posicao);
        itens.append(QJsonArray{
            static_cast<int>(item->command()),
            temPosicao ? numero(posicao.latitude(), 7) : QJsonValue(QJsonValue::Null),
            temPosicao ? numero(posicao.longitude(), 7) : QJsonValue(QJsonValue::Null),
            temPosicao ? numero(item->param7(), 2) : QJsonValue(QJsonValue::Null),
            numero(item->param1(), 3),
            numero(item->param2(), 3),
            numero(item->param3(), 3),
            numero(item->param4(), 3),
        });
    }
    if (!itens.isEmpty()) {
        _registro->registrar(QStringLiteral("missao_enviada"), {{QStringLiteral("itens"), itens}}, _nome(veiculo));
    }
}

void RBCaptura::_cercaEnviada(Vehicle *veiculo)
{
    QJsonArray poligonos;
    for (const QGCFencePolygon &poligono : veiculo->geoFenceManager()->polygons()) {
        QJsonArray pontos;
        for (const QGeoCoordinate &vertice : poligono.coordinateList()) {
            pontos.append(ponto(vertice));
        }
        poligonos.append(QJsonObject{{QStringLiteral("permitida"), poligono.inclusion()}, {QStringLiteral("pontos"), pontos}});
    }
    if (!poligonos.isEmpty() || !veiculo->geoFenceManager()->circles().isEmpty()) {
        _registro->registrar(QStringLiteral("cerca_enviada"),
                             {{QStringLiteral("poligonos"), poligonos},
                              {QStringLiteral("circulos"), veiculo->geoFenceManager()->circles().size()}},
                             _nome(veiculo));
    }
}

void RBCaptura::_comando(Vehicle *veiculo, int comando, int resultado)
{
    const auto nome = comandos().constFind(comando);
    if ((nome == comandos().constEnd()) || !_drones.contains(veiculo)) {
        return;
    }
    _registro->registrar(QStringLiteral("comando"),
                         {{QStringLiteral("nome"), *nome},
                          {QStringLiteral("codigo"), comando},
                          {QStringLiteral("aceito"), resultado == MAV_RESULT_ACCEPTED},
                          {QStringLiteral("resultado"), resultado}},
                         _nome(veiculo), _drones.value(veiculo).vooId);
}

// --- Logs -------------------------------------------------------------------

void RBCaptura::_procuraLogs()
{
    const QDateTime desde = _registro->avisadoEm();
    if (!desde.isValid()) {
        return;
    }

    AppSettings *const ajustes = SettingsManager::instance()->appSettings();
    const QList<QPair<QString, QString>> pastas = {
        {ajustes->telemetrySavePath(), QStringLiteral("telemetria")},
        {ajustes->logSavePath(), QStringLiteral("drone")},
    };
    static const QStringList filtros = {QStringLiteral("*.tlog"), QStringLiteral("*.bin"), QStringLiteral("*.ulg")};

    QSettings memoria;
    QStringList naFila = memoria.value(kChaveLogs).toStringList();
    const qsizetype antes = naFila.size();

    for (const auto &[pasta, origem] : pastas) {
        if (pasta.isEmpty()) {
            continue;
        }
        const QFileInfoList arquivos = QDir(pasta).entryInfoList(filtros, QDir::Files, QDir::Time | QDir::Reversed);
        for (const QFileInfo &arquivo : arquivos) {
            const QString chave = QStringLiteral("%1|%2").arg(arquivo.fileName()).arg(arquivo.size());
            // Arquivos de antes do aviso, vazios ou ainda sendo gravados ficam de fora.
            if ((arquivo.size() == 0) || (arquivo.lastModified() < desde) ||
                (arquivo.lastModified().secsTo(QDateTime::currentDateTime()) < kArquivoParadoS) || naFila.contains(chave)) {
                continue;
            }
            _registro->registrarArquivo(arquivo.absoluteFilePath(), {{QStringLiteral("origem"), origem}});
            naFila.append(chave);
        }
    }

    if (naFila.size() != antes) {
        memoria.setValue(kChaveLogs, naFila.mid(std::max<qsizetype>(0, naFila.size() - 5000)));
    }
}
