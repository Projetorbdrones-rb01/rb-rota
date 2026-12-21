#pragma once

#include <QtCore/QDateTime>
#include <QtCore/QHash>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>
#include <QtCore/QMap>
#include <QtCore/QObject>
#include <QtCore/QTimer>
#include <QtCore/QVariant>
#include <QtPositioning/QGeoCoordinate>

class Fact;
class RBRegistro;
class Vehicle;

/// Observa o aplicativo e o drone e transforma o que acontece em registros:
/// conexao, voos com trajeto, missoes, cercas, parametros, comandos e logs.
/// So observa: nunca envia nada ao drone.
class RBCaptura : public QObject
{
    Q_OBJECT

public:
    explicit RBCaptura(RBRegistro *registro, QObject *parent = nullptr);

    void inicia();

private:
    struct Alteracao
    {
        QVariant antigo;
        QVariant novo;
        QString descricao;
        QString situacao;
    };

    struct Drone
    {
        // Voo em andamento
        QString vooId;
        QDateTime inicio;
        QJsonArray trajeto;
        QGeoCoordinate ultima;
        double distancia = 0;
        double alturaMaxima = 0;
        qint64 ultimoPontoMs = 0;
        qint64 intervaloMs = 2000;
        QJsonArray modos;
        // Parametros
        QHash<QString, QVariant> confirmados;
        QMap<QString, Alteracao> alteracoes;
        QTimer *agrupador = nullptr;
    };

    void _droneConectado(Vehicle *veiculo);
    void _droneRemovido(Vehicle *veiculo);
    void _armou(Vehicle *veiculo, bool armado);
    void _moveu(Vehicle *veiculo, const QGeoCoordinate &posicao);
    void _encerraVoo(Vehicle *veiculo, bool conexaoPerdida);
    void _observaParametro(Vehicle *veiculo, int componente, Fact *fato);
    void _descarregaParametros(Vehicle *veiculo);
    void _missaoEnviada(Vehicle *veiculo);
    void _cercaEnviada(Vehicle *veiculo);
    void _comando(Vehicle *veiculo, int comando, int resultado);
    void _procuraLogs();

    static QString _nome(Vehicle *veiculo);

    RBRegistro *const _registro;
    QHash<Vehicle *, Drone> _drones;
    QTimer _relogioLogs;
};
