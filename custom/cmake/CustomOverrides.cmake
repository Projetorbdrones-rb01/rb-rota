# RB Rota - identidade do aplicativo e opcoes de compilacao.
# Este arquivo e lido pelo QGroundControl antes de configurar o projeto.

set(_rb_dir "${CMAKE_SOURCE_DIR}/${QGC_CUSTOM_DIR}")

# --- Nome e empresa ---------------------------------------------------------
# O nome interno nao pode ter espaco (vira nome do .exe e da pasta de dados).
# No Android, o nome exibido "RB Rota" e definido em custom/CMakeLists.txt.
set(QGC_APP_NAME "RB-Rota" CACHE STRING "Application name" FORCE)
set(QGC_APP_DESCRIPTION "Estacao de controle de voo da RB Drones" CACHE STRING "Application description" FORCE)
set(QGC_APP_COPYRIGHT "RB Drones. Baseado no QGroundControl, (c) QGroundControl. Licenca GPLv3." CACHE STRING "Copyright notice" FORCE)
set(QGC_ORG_NAME "RB Drones" CACHE STRING "Organization name" FORCE)
set(QGC_ORG_DOMAIN "rbdrones.com.br" CACHE STRING "Organization domain" FORCE)

# Identificador do app. Depois de entregar para clientes, NAO mude:
# o Android passaria a tratar como outro aplicativo.
set(QGC_PACKAGE_NAME "br.com.rbdrones.rota" CACHE STRING "Package identifier" FORCE)
set(QGC_ANDROID_PACKAGE_NAME "br.com.rbdrones.rota" CACHE STRING "Android package identifier" FORCE)

# --- Icones do Windows ------------------------------------------------------
set(QGC_WINDOWS_ICON_PATH "${_rb_dir}/deploy/windows/rb-rota.ico" CACHE FILEPATH "Windows application icon" FORCE)
set(QGC_WINDOWS_INSTALL_HEADER_PATH "${_rb_dir}/deploy/windows/installheader.bmp" CACHE FILEPATH "Windows installer header image" FORCE)

# --- Funcoes ----------------------------------------------------------------
# Todas as funcoes ficam ligadas, com ArduPilot e PX4.
set(QGC_DISABLE_APM_PLUGIN_FACTORY OFF CACHE BOOL "Disable ArduPilot plugin factory" FORCE)
set(QGC_DISABLE_PX4_PLUGIN_FACTORY OFF CACHE BOOL "Disable PX4 plugin factory" FORCE)
