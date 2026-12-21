# RB Rota

Estação de controle de voo da **RB Drones** para o SIYI MK15 (Android) e Windows.

O RB Rota é uma versão modificada do [QGroundControl](https://github.com/mavlink/qgroundcontrol) 5.1.5. Este repositório guarda só a personalização; o código base é baixado na versão exata durante a compilação.

## O que muda em relação ao QGroundControl

| Item | RB Rota |
|---|---|
| Nome, ícones e tela de abertura | Marca RB Drones |
| Cores | Azul `#253362` e verde-limão `#BDD016` |
| Página "Ajuda" | Marca, licença e links de suporte |
| Missão criada sem drone conectado | Começa como ArduPilot (pode trocar para PX4) |
| Funções | Todas mantidas, com ArduPilot e PX4 |

As cores de alerta, de estado do voo e das linhas no mapa são as originais, por segurança.

## Como gerar os instaladores

A compilação começa sozinha quando algo em `custom/` muda. Para rodar à mão:

1. Neste repositório, abra a aba **Actions**.
2. Escolha **Compilar RB Rota** e clique em **Run workflow**.
3. Quando terminar, abra a execução e baixe em **Artifacts**:
   - `RB-Rota-MK15`: APK para o controle
   - `RB-Rota-Windows`: instalador para PC

## Primeiro teste

1. Tire as hélices do drone.
2. Instale o APK no MK15. O RB Rota fica ao lado do QGroundControl, sem substituir nem apagar nada.
3. Feche o QGroundControl antes de abrir o RB Rota: os dois não usam a mesma conexão ao mesmo tempo.
4. Autorize o acesso à porta USB quando o Android perguntar. Se você usa conexão UDP ou Bluetooth, crie de novo em Configurações, porque nada é copiado do outro app.
5. Confira telemetria, vídeo, modo de voo, bateria, GPS e leitura de parâmetros.
6. Só depois faça um voo curto, em área aberta, com o rádio pronto para assumir o controle.

## Assinatura do APK (antes de entregar a clientes)

Sem configuração, o APK sai com uma assinatura de teste, diferente a cada compilação. Para atualizar um app de teste é preciso desinstalar o anterior, o que apaga as configurações.

Para a versão definitiva, cadastre em **Settings > Secrets and variables > Actions**:

- `RB_KEYSTORE_BASE64`: arquivo da chave (alias `rb-rota`) em base64
- `RB_KEYSTORE_SENHA`: senha da chave

Guarde a chave e a senha em local seguro, fora do repositório. Quem perde a chave não consegue mais atualizar o app já instalado nos clientes.

## Onde mexer

| Para mudar | Arquivo |
|---|---|
| Nome e identificador | `custom/cmake/CustomOverrides.cmake` |
| Nome exibido no Android | `custom/CMakeLists.txt` |
| Cores | `custom/src/RBRotaPlugin.cc` |
| Página de ajuda | `custom/src/SobreRBRota.qml` |
| Logos | `custom/res/img/` |
| Versão base | `QGC_TAG` e `QGC_COMMIT` em `.github/workflows/compilar.yml` |

## Licença

Código sob a **GNU GPL v3** (arquivo `LICENSE`), a mesma opção de licença do QGroundControl usada com o Qt de código aberto. Quem recebe o aplicativo tem direito ao código-fonte desta versão. O nome e o logo RB Drones pertencem à RB Drones.

O RB Rota não é um produto oficial do projeto QGroundControl nem é endossado por ele.
