import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

import QGroundControl
import QGroundControl.Controls
import RBRota

// Login da equipe, mostrado na abertura quando ninguem esta logado.
// "Agora nao" sempre funciona: o login nunca impede o controle do drone.
QGCPopupDialog {
    id: dialogo

    title: qsTr("Entrar no RB Rota")
    buttons: Dialog.NoButton

    property int promptId: 0

    function entrar() {
        Qt.inputMethod.hide()
        Registro.entrar(campoEmail.text, campoSenha.text)
        campoSenha.text = ""
    }

    Component.onCompleted: Registro.avisoExibido()

    Connections {
        target: Registro
        function onContaAlterada() {
            if (Registro.logado) {
                dialogo.close()
            }
        }
    }

    ColumnLayout {
        width: Math.min(ScreenTools.defaultFontPixelWidth * 52, dialogo.maxContentAvailableWidth)
        spacing: ScreenTools.defaultFontPixelHeight * 0.6

        AvisoRegistro { Layout.fillWidth: true }

        QGCTextField {
            id: campoEmail
            Layout.fillWidth: true
            placeholderText: qsTr("E-mail")
            inputMethodHints: Qt.ImhEmailCharactersOnly | Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
            enabled: !Registro.ocupado
        }

        QGCTextField {
            id: campoSenha
            Layout.fillWidth: true
            placeholderText: qsTr("Senha")
            echoMode: TextInput.Password
            inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
            enabled: !Registro.ocupado
            onAccepted: dialogo.entrar()
        }

        QGCLabel {
            Layout.fillWidth: true
            visible: Registro.erro !== ""
            text: Registro.erro
            color: QGroundControl.globalPalette.warningText
            wrapMode: Text.WordWrap
        }

        RowLayout {
            Layout.fillWidth: true

            QGCButton {
                text: qsTr("Agora não")
                onClicked: dialogo.close()
            }

            Item { Layout.fillWidth: true }

            QGCButton {
                primary: true
                text: Registro.ocupado ? qsTr("Entrando...") : qsTr("Entrar")
                enabled: !Registro.ocupado
                onClicked: dialogo.entrar()
            }
        }
    }
}
