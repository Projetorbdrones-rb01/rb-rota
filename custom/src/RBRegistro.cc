#include "RBRegistro.h"

#include <algorithm>

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QSaveFile>
#include <QtCore/QSysInfo>
#include <QtCore/QUrl>
#include <QtCore/QUuid>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>

namespace {

constexpr int kIntervaloMs = 30 * 1000;
constexpr int kPausaSemRedeS = 60;
constexpr int kPausaSemPermissaoS = 10 * 60;
constexpr int kMaxFila = 20000;

// Campos internos da fila: nunca vao para o servidor com este nome.
const QString kCampoArquivo = QStringLiteral("_arquivo");

QString aparelho()
{
    return QStringLiteral("%1 (%2)").arg(QSysInfo::prettyProductName(), QSysInfo::machineHostName()).left(160);
}

QJsonObject leObjeto(const QString &caminho)
{
    QFile arquivo(caminho);
    if (!arquivo.open(QIODevice::ReadOnly)) {
        return {};
    }
    return QJsonDocument::fromJson(arquivo.readAll()).object();
}

bool gravaObjeto(const QString &caminho, const QJsonObject &objeto)
{
    QSaveFile arquivo(caminho);
    if (!arquivo.open(QIODevice::WriteOnly)) {
        return false;
    }
    (void) arquivo.write(QJsonDocument(objeto).toJson(QJsonDocument::Compact));
    return arquivo.commit();
}

} // namespace

RBRegistro::RBRegistro(const QString &endereco, const QString &chave, const QString &pasta, QObject *parent)
    : QObject(parent)
    , _endereco(endereco)
    , _chave(chave.toUtf8())
    , _pasta(pasta)
    , _fila(pasta + QStringLiteral("/fila"))
    , _recusados(pasta + QStringLiteral("/recusados"))
{
    (void) QDir().mkpath(_fila);
    (void) QDir().mkpath(_recusados);

    const QJsonObject estado = leObjeto(_pasta + QStringLiteral("/conta.json"));
    _email = estado.value(QStringLiteral("email")).toString();
    _usuarioId = estado.value(QStringLiteral("usuario")).toString();
    _renovacao = estado.value(QStringLiteral("renovacao")).toString();
    _avisadoEm = QDateTime::fromString(estado.value(QStringLiteral("avisado_em")).toString(), Qt::ISODateWithMs);

    _contaPendentes();

    (void) connect(&_relogio, &QTimer::timeout, this, &RBRegistro::_processa);
    _relogio.start(kIntervaloMs);
}

void RBRegistro::avisoExibido()
{
    if (!_avisadoEm.isValid()) {
        _avisadoEm = QDateTime::currentDateTimeUtc();
        _salvaEstado();
    }
}

void RBRegistro::entrar(const QString &email, const QString &senha)
{
    if (_ocupado) {
        return;
    }
    const QString limpo = email.trimmed().toLower();
    if (limpo.isEmpty() || senha.isEmpty()) {
        _defineErro(tr("Preencha o e-mail e a senha."));
        return;
    }
    _defineErro(QString());
    _defineOcupado(true);
    _autentica(QStringLiteral("password"), {{QStringLiteral("email"), limpo}, {QStringLiteral("password"), senha}}, true);
}

void RBRegistro::sair()
{
    if (!logado()) {
        return;
    }
    registrar(QStringLiteral("logout"));
    if (!_token.isEmpty()) {
        QNetworkReply *const resposta = _rede.post(_pedido(QStringLiteral("/auth/v1/logout?scope=local"), true), QByteArray());
        (void) connect(resposta, &QNetworkReply::finished, resposta, &QObject::deleteLater);
    }
    _esqueceSessao();
}

void RBRegistro::registrar(const QString &tipo, const QJsonObject &dados, const QString &drone, const QString &vooId)
{
    if (!_avisadoEm.isValid()) {
        return;
    }

    QJsonObject completos = dados;
    if (logado()) {
        // Quem estava logado na hora. O envio pode acontecer depois, com outra pessoa logada.
        completos.insert(QStringLiteral("autor"), _email);
    }

    QJsonObject registro{
        {QStringLiteral("id"), QUuid::createUuid().toString(QUuid::WithoutBraces)},
        {QStringLiteral("tipo"), tipo},
        {QStringLiteral("ocorreu_em"), QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)},
        {QStringLiteral("sem_login"), !logado()},
        {QStringLiteral("aparelho"), aparelho()},
        {QStringLiteral("versao_app"), QCoreApplication::applicationVersion().left(60)},
        {QStringLiteral("dados"), completos},
    };
    if (!drone.isEmpty()) {
        registro.insert(QStringLiteral("drone"), drone.left(120));
    }
    if (!vooId.isEmpty()) {
        registro.insert(QStringLiteral("voo_id"), vooId);
    }
    _enfileira(registro);
}

void RBRegistro::registrarArquivo(const QString &caminho, const QJsonObject &dados)
{
    if (!_avisadoEm.isValid()) {
        return;
    }

    const QFileInfo info(caminho);
    QJsonObject completos = dados;
    completos.insert(QStringLiteral("nome"), info.fileName().left(200));
    completos.insert(QStringLiteral("bytes"), info.size());

    if (info.size() > kMaxArquivo) {
        completos.insert(QStringLiteral("motivo"), QStringLiteral("maior que 50 MB"));
        registrar(QStringLiteral("log_nao_enviado"), completos);
        return;
    }

    if (logado()) {
        completos.insert(QStringLiteral("autor"), _email);
    }
    _enfileira({
        {QStringLiteral("id"), QUuid::createUuid().toString(QUuid::WithoutBraces)},
        {QStringLiteral("tipo"), QStringLiteral("log_enviado")},
        {QStringLiteral("ocorreu_em"), info.lastModified().toUTC().toString(Qt::ISODateWithMs)},
        {QStringLiteral("sem_login"), !logado()},
        {QStringLiteral("aparelho"), aparelho()},
        {QStringLiteral("versao_app"), QCoreApplication::applicationVersion().left(60)},
        {QStringLiteral("dados"), completos},
        {kCampoArquivo, info.absoluteFilePath()},
    });
}

// --- Conta ------------------------------------------------------------------

QNetworkRequest RBRegistro::_pedido(const QString &caminho, bool comToken) const
{
    QNetworkRequest pedido(QUrl(_endereco + caminho));
    pedido.setRawHeader("apikey", _chave);
    pedido.setHeader(QNetworkRequest::ContentTypeHeader, QByteArrayLiteral("application/json"));
    pedido.setTransferTimeout(60 * 1000);
    if (comToken) {
        pedido.setRawHeader("Authorization", QByteArrayLiteral("Bearer ") + _token);
    }
    return pedido;
}

RBRegistro::Resultado RBRegistro::_avalia(QNetworkReply *resposta, const QByteArray &corpo)
{
    const int codigo = resposta->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if ((codigo >= 200) && (codigo < 300)) {
        return Resultado::Ok;
    }
    if ((codigo == 0) || (codigo == 408) || (codigo == 429) || (codigo >= 500)) {
        return Resultado::SemRede;
    }

    // O armazenamento de arquivos responde 400 e poe o codigo verdadeiro no corpo.
    int real = codigo;
    if (codigo == 400) {
        const QJsonValue interno = QJsonDocument::fromJson(corpo).object().value(QStringLiteral("statusCode"));
        const int lido = interno.isString() ? interno.toString().toInt() : interno.toInt();
        if (lido >= 400) {
            real = lido;
        }
    }
    switch (real) {
    case 401:
        return Resultado::TokenVencido;
    case 403:
        return Resultado::SemPermissao;
    case 409:
        return Resultado::Ok;  // Ja tinha chegado numa tentativa anterior.
    default:
        return Resultado::Recusado;
    }
}

void RBRegistro::_autentica(const QString &tipo, const QJsonObject &corpo, bool loginManual)
{
    _renovando = true;
    QNetworkReply *const resposta = _rede.post(_pedido(QStringLiteral("/auth/v1/token?grant_type=") + tipo, false),
                                               QJsonDocument(corpo).toJson(QJsonDocument::Compact));
    (void) connect(resposta, &QNetworkReply::finished, this, [this, resposta, loginManual]() {
        resposta->deleteLater();
        _renovando = false;
        const QByteArray lido = resposta->readAll();
        const Resultado resultado = _avalia(resposta, lido);

        if (resultado == Resultado::Ok) {
            _guardaSessao(QJsonDocument::fromJson(lido).object());
            if (loginManual && logado()) {
                registrar(QStringLiteral("login"));
            }
        } else if (loginManual) {
            _defineErro((resultado == Resultado::SemRede)
                            ? tr("Sem conexão com a internet. Você pode voar e entrar depois.")
                            : tr("E-mail ou senha incorretos."));
        } else if (resultado == Resultado::SemRede) {
            _aguarda(kPausaSemRedeS);
        } else {
            // Sessao encerrada pelo administrador ou vencida: pede login de novo, sem perder a fila.
            _esqueceSessao();
        }

        if (loginManual) {
            _defineOcupado(false);
        }
        _processa();
    });
}

void RBRegistro::_guardaSessao(const QJsonObject &sessao)
{
    const QString renovacao = sessao.value(QStringLiteral("refresh_token")).toString();
    const QByteArray token = sessao.value(QStringLiteral("access_token")).toString().toUtf8();
    const QJsonObject usuario = sessao.value(QStringLiteral("user")).toObject();
    if (renovacao.isEmpty() || token.isEmpty()) {
        _defineErro(tr("Resposta inesperada do servidor."));
        return;
    }
    _renovacao = renovacao;
    _token = token;
    _tokenVence = QDateTime::currentDateTimeUtc().addSecs(sessao.value(QStringLiteral("expires_in")).toInt(3600) - 60);
    _email = usuario.value(QStringLiteral("email")).toString(_email);
    _usuarioId = usuario.value(QStringLiteral("id")).toString(_usuarioId);
    _pausaAte = QDateTime();
    _salvaEstado();
    emit contaAlterada();
}

void RBRegistro::_esqueceSessao()
{
    _renovacao.clear();
    _token.clear();
    _tokenVence = QDateTime();
    _email.clear();
    _usuarioId.clear();
    _salvaEstado();
    emit contaAlterada();
}

void RBRegistro::_salvaEstado() const
{
    // Guarda so o codigo de renovacao da sessao. A senha nunca e gravada.
    const QString caminho = _pasta + QStringLiteral("/conta.json");
    if (gravaObjeto(caminho, {
            {QStringLiteral("email"), _email},
            {QStringLiteral("usuario"), _usuarioId},
            {QStringLiteral("renovacao"), _renovacao},
            {QStringLiteral("avisado_em"), _avisadoEm.toString(Qt::ISODateWithMs)},
        })) {
        (void) QFile::setPermissions(caminho, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }
}

void RBRegistro::_defineErro(const QString &erro)
{
    if (_erro != erro) {
        _erro = erro;
        emit erroAlterado();
    }
}

void RBRegistro::_defineOcupado(bool ocupado)
{
    if (_ocupado != ocupado) {
        _ocupado = ocupado;
        emit ocupadoAlterado();
    }
}

// --- Fila -------------------------------------------------------------------

void RBRegistro::_enfileira(const QJsonObject &item)
{
    if (_pendentes >= kMaxFila) {
        return;
    }
    // O nome comeca com a hora, sempre crescente, para a fila sair na ordem em que as coisas aconteceram.
    _ultimoNome = std::max(QDateTime::currentMSecsSinceEpoch(), _ultimoNome + 1);
    const QString nome = QStringLiteral("%1-%2.json")
                             .arg(_ultimoNome, 14, 10, QLatin1Char('0'))
                             .arg(item.value(QStringLiteral("id")).toString());
    if (gravaObjeto(_fila + QLatin1Char('/') + nome, item)) {
        ++_pendentes;
        emit pendentesAlterado();
    }
    QTimer::singleShot(0, this, &RBRegistro::_processa);
}

void RBRegistro::_contaPendentes()
{
    const int total = static_cast<int>(QDir(_fila).entryList({QStringLiteral("*.json")}, QDir::Files).size());
    if (total != _pendentes) {
        _pendentes = total;
        emit pendentesAlterado();
    }
}

void RBRegistro::_aguarda(int segundos)
{
    _pausaAte = QDateTime::currentDateTimeUtc().addSecs(segundos);
}

void RBRegistro::_processa()
{
    const QDateTime agora = QDateTime::currentDateTimeUtc();
    if (_enviando || _renovando || !logado() || (_pausaAte.isValid() && (agora < _pausaAte))) {
        return;
    }

    const QStringList itens = QDir(_fila).entryList({QStringLiteral("*.json")}, QDir::Files, QDir::Name);
    if (itens.isEmpty()) {
        _contaPendentes();
        return;
    }

    if (_token.isEmpty() || !_tokenVence.isValid() || (agora >= _tokenVence)) {
        _autentica(QStringLiteral("refresh_token"), {{QStringLiteral("refresh_token"), _renovacao}}, false);
        return;
    }

    const QString item = _fila + QLatin1Char('/') + itens.first();
    const QJsonObject registro = leObjeto(item);
    if (registro.isEmpty()) {
        (void) QFile::remove(item);  // Arquivo corrompido, por exemplo por falta de energia.
        _contaPendentes();
        QTimer::singleShot(0, this, &RBRegistro::_processa);
        return;
    }

    _enviando = true;
    if (registro.contains(kCampoArquivo)) {
        _enviaArquivo(item, registro);
    } else {
        _enviaRegistro(item, registro);
    }
}

void RBRegistro::_enviaArquivo(const QString &item, QJsonObject registro)
{
    const QString origem = registro.value(kCampoArquivo).toString();
    QJsonObject dados = registro.value(QStringLiteral("dados")).toObject();
    auto *const arquivo = new QFile(origem);

    if (!arquivo->open(QIODevice::ReadOnly)) {
        delete arquivo;
        registro.remove(kCampoArquivo);
        dados.insert(QStringLiteral("motivo"), QStringLiteral("arquivo apagado antes do envio"));
        registro.insert(QStringLiteral("dados"), dados);
        registro.insert(QStringLiteral("tipo"), QStringLiteral("log_nao_enviado"));
        (void) gravaObjeto(item, registro);
        _enviaRegistro(item, registro);
        return;
    }

    const QString destino = QStringLiteral("%1/%2/%3.%4")
                                .arg(_usuarioId, registro.value(QStringLiteral("ocorreu_em")).toString().left(10),
                                     registro.value(QStringLiteral("id")).toString(),
                                     QFileInfo(origem).suffix().toLower());
    QNetworkRequest pedido = _pedido(QStringLiteral("/storage/v1/object/logs/") + destino, true);
    pedido.setHeader(QNetworkRequest::ContentTypeHeader, QByteArrayLiteral("application/octet-stream"));
    pedido.setTransferTimeout(10 * 60 * 1000);

    QNetworkReply *const resposta = _rede.post(pedido, arquivo);
    arquivo->setParent(resposta);
    (void) connect(resposta, &QNetworkReply::finished, this, [this, resposta, item, registro, dados, destino]() mutable {
        resposta->deleteLater();
        const Resultado resultado = _avalia(resposta, resposta->readAll());
        if (resultado == Resultado::Ok) {
            // Arquivo no servidor: falta so o registro que aponta para ele.
            registro.remove(kCampoArquivo);
            dados.insert(QStringLiteral("arquivo"), destino);
            registro.insert(QStringLiteral("dados"), dados);
            (void) gravaObjeto(item, registro);
            _enviaRegistro(item, registro);
        } else {
            _conclui(item, resultado);
        }
    });
}

void RBRegistro::_enviaRegistro(const QString &item, const QJsonObject &registro)
{
    QNetworkRequest pedido = _pedido(QStringLiteral("/rest/v1/eventos"), true);
    pedido.setRawHeader("Prefer", "return=minimal");
    QNetworkReply *const resposta = _rede.post(pedido, QJsonDocument(registro).toJson(QJsonDocument::Compact));
    (void) connect(resposta, &QNetworkReply::finished, this, [this, resposta, item]() {
        resposta->deleteLater();
        _conclui(item, _avalia(resposta, resposta->readAll()));
    });
}

void RBRegistro::_conclui(const QString &item, Resultado resultado)
{
    _enviando = false;
    switch (resultado) {
    case Resultado::Ok:
        (void) QFile::remove(item);
        _recusasDeToken = 0;
        break;
    case Resultado::Recusado:
        // Um registro que o servidor nao aceita nao pode travar os proximos.
        (void) QFile::rename(item, _recusados + QLatin1Char('/') + QFileInfo(item).fileName());
        break;
    case Resultado::TokenVencido:
        _token.clear();
        if (++_recusasDeToken > 1) {
            _aguarda(kPausaSemPermissaoS);  // Nem um token novo serviu: nao insiste sem parar.
        }
        break;
    case Resultado::SemRede:
        _aguarda(kPausaSemRedeS);
        break;
    case Resultado::SemPermissao:
        _aguarda(kPausaSemPermissaoS);
        break;
    }
    _contaPendentes();
    QTimer::singleShot(0, this, &RBRegistro::_processa);
}
