#pragma once

#include <QtCore/QByteArray>
#include <QtCore/QDateTime>
#include <QtCore/QJsonObject>
#include <QtCore/QObject>
#include <QtCore/QString>
#include <QtCore/QTimer>
#include <QtNetwork/QNetworkAccessManager>

class QNetworkReply;
class QNetworkRequest;

/// Conta da equipe e envio dos registros de uso para a RB Drones.
///
/// Cada registro vira um arquivo na fila local e so sai de la depois que o servidor
/// confirma o recebimento, entao nada se perde sem internet. Nenhuma falha aqui
/// interfere no controle do drone.
class RBRegistro : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool logado READ logado NOTIFY contaAlterada)
    Q_PROPERTY(QString email READ email NOTIFY contaAlterada)
    Q_PROPERTY(bool ocupado READ ocupado NOTIFY ocupadoAlterado)
    Q_PROPERTY(QString erro READ erro NOTIFY erroAlterado)
    Q_PROPERTY(int pendentes READ pendentes NOTIFY pendentesAlterado)

public:
    RBRegistro(const QString &endereco, const QString &chave, const QString &pasta, QObject *parent = nullptr);

    bool logado() const { return !_renovacao.isEmpty(); }
    QString email() const { return _email; }
    bool ocupado() const { return _ocupado; }
    QString erro() const { return _erro; }
    int pendentes() const { return _pendentes; }

    /// Momento em que o aviso de registro foi mostrado neste aparelho. Antes dele nada e registrado.
    QDateTime avisadoEm() const { return _avisadoEm; }

    Q_INVOKABLE void avisoExibido();
    Q_INVOKABLE void entrar(const QString &email, const QString &senha);
    Q_INVOKABLE void sair();

    /// Coloca um registro na fila de envio.
    void registrar(const QString &tipo, const QJsonObject &dados = {}, const QString &drone = {}, const QString &vooId = {});

    /// Coloca um arquivo de log na fila de envio.
    void registrarArquivo(const QString &caminho, const QJsonObject &dados = {});

    static constexpr qint64 kMaxArquivo = 50LL * 1024 * 1024;

signals:
    void contaAlterada();
    void ocupadoAlterado();
    void erroAlterado();
    void pendentesAlterado();

private:
    enum class Resultado { Ok, SemRede, TokenVencido, SemPermissao, Recusado };

    QNetworkRequest _pedido(const QString &caminho, bool comToken) const;
    static Resultado _avalia(QNetworkReply *resposta, const QByteArray &corpo);
    void _autentica(const QString &tipo, const QJsonObject &corpo, bool loginManual);
    void _guardaSessao(const QJsonObject &sessao);
    void _esqueceSessao();
    void _salvaEstado() const;
    void _defineErro(const QString &erro);
    void _defineOcupado(bool ocupado);

    void _enfileira(const QJsonObject &item);
    void _contaPendentes();
    void _processa();
    void _enviaArquivo(const QString &item, QJsonObject registro);
    void _enviaRegistro(const QString &item, const QJsonObject &registro);
    void _conclui(const QString &item, Resultado resultado);
    void _aguarda(int segundos);

    const QString _endereco;
    const QByteArray _chave;
    const QString _pasta;
    const QString _fila;
    const QString _recusados;

    QNetworkAccessManager _rede;
    QTimer _relogio;

    QString _email;
    QString _usuarioId;
    QString _renovacao;
    QByteArray _token;
    QDateTime _tokenVence;
    QDateTime _avisadoEm;

    QString _erro;
    int _pendentes = 0;
    bool _ocupado = false;
    bool _renovando = false;
    bool _enviando = false;
    int _recusasDeToken = 0;
    qint64 _ultimoNome = 0;
    QDateTime _pausaAte;
};
