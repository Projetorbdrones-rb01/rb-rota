import QtQuick
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls
import RBRota

// Pagina "Ajuda" do RB Rota: marca, creditos, licenca e links de suporte.
Rectangle {
    id: pagina

    objectName: "settingsPage_Help"
    anchors.fill: parent
    color: paleta.window

    readonly property real espaco: ScreenTools.defaultFontPixelHeight
    readonly property var links: [
        { nome: qsTr("Código-fonte do RB Rota"), url: "https://github.com/Projetorbdrones-rb01/rb-rota" },
        { nome: qsTr("Manual do aplicativo base (QGroundControl)"), url: "https://docs.qgroundcontrol.com" },
        { nome: qsTr("Fórum do ArduPilot"), url: "https://discuss.ardupilot.org" },
        { nome: qsTr("Fórum do PX4"), url: "https://discuss.px4.io" },
        { nome: qsTr("Código do QGroundControl"), url: "https://github.com/mavlink/qgroundcontrol" }
    ]

    QGCPalette { id: paleta; colorGroupEnabled: true }

    QGCPopupDialogFactory {
        id: entrarFactory
        dialogComponent: Component { EntrarRBRota { } }
    }

    QGCFlickable {
        anchors.fill: parent
        anchors.margins: pagina.espaco
        contentWidth: width
        contentHeight: conteudo.height
        clip: true

        ColumnLayout {
            id: conteudo
            width: parent.width
            spacing: pagina.espaco

            Image {
                Layout.preferredHeight: pagina.espaco * 6
                fillMode: Image.PreserveAspectFit
                sourceSize.height: height
                source: paleta.globalTheme === QGCPalette.Light ? "qrc:/rb/logo-claro.svg" : "qrc:/rb/logo-escuro.svg"
            }

            QGCLabel {
                text: "RB Rota"
                font.pointSize: ScreenTools.largeFontPointSize
            }

            QGCLabel {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: qsTr("Estação de controle de voo da RB Drones. Baseado no QGroundControl %1.").arg(QGroundControl.qgcVersion)
            }

            QGCLabel {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: qsTr("Software livre sob a licença GPLv3, sem garantia. Você tem direito ao código-fonte desta versão, disponível no link abaixo. Este aplicativo não é um produto oficial do projeto QGroundControl.")
            }

            QGCLabel {
                text: qsTr("Conta e registro de uso")
                font.pointSize: ScreenTools.mediumFontPointSize
            }

            AvisoRegistro { Layout.fillWidth: true }

            RowLayout {
                spacing: pagina.espaco

                QGCLabel {
                    text: Registro.logado ? qsTr("Logado como %1").arg(Registro.email) : qsTr("Ninguém logado")
                }

                QGCButton {
                    text: Registro.logado ? qsTr("Sair") : qsTr("Entrar")
                    onClicked: Registro.logado ? Registro.sair() : entrarFactory.open()
                }
            }

            QGCLabel {
                visible: Registro.pendentes > 0
                text: qsTr("Registros aguardando internet ou login: %1").arg(Registro.pendentes)
            }

            Repeater {
                model: pagina.links

                QGCLabel {
                    required property var modelData

                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    linkColor: paleta.text
                    text: "%1: <a href=\"%2\">%2</a>".arg(modelData.nome).arg(modelData.url)
                    onLinkActivated: (link) => Qt.openUrlExternally(link)
                }
            }
        }
    }
}
