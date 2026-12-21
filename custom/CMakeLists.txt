# RB Rota - camada de personalizacao sobre o QGroundControl.
message(STATUS "RB Rota: aplicando personalizacao")

# --- Android: icones, abertura e nome exibido -------------------------------
if(ANDROID)
    set(_rb_android "${CMAKE_BINARY_DIR}/rb-rota-android")
    file(REMOVE_RECURSE "${_rb_android}")
    file(COPY "${CMAKE_SOURCE_DIR}/android/" DESTINATION "${_rb_android}")
    file(COPY "${CMAKE_CURRENT_SOURCE_DIR}/android/" DESTINATION "${_rb_android}")

    set(_rb_manifest "${_rb_android}/AndroidManifest.xml")
    file(READ "${_rb_manifest}" _rb_xml)
    string(REPLACE "-- %%INSERT_APP_NAME%% --" "RB Rota" _rb_xml_novo "${_rb_xml}")
    if(_rb_xml_novo STREQUAL _rb_xml)
        message(FATAL_ERROR "RB Rota: nome do app nao encontrado no AndroidManifest.xml")
    endif()
    file(WRITE "${_rb_manifest}" "${_rb_xml_novo}")

    set(QGC_ANDROID_PACKAGE_SOURCE_DIR "${_rb_android}" CACHE PATH "Android package source directory" FORCE)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${CMAKE_SOURCE_DIR}/android/AndroidManifest.xml"
        "${CMAKE_CURRENT_SOURCE_DIR}/android"
    )
endif()

# --- Logos e telas proprias -------------------------------------------------
set(QGC_RESOURCES ${QGC_RESOURCES} "${CMAKE_CURRENT_SOURCE_DIR}/rb-rota.qrc"
    CACHE STRING "Paths to .qrc Resources" FORCE)

# --- Codigo -----------------------------------------------------------------
set(CUSTOM_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/src/RBCaptura.cc"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/RBCaptura.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/RBConfig.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/RBRegistro.cc"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/RBRegistro.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/RBRotaPlugin.cc"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/RBRotaPlugin.h"
    CACHE INTERNAL "" FORCE)
set(CUSTOM_INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/src" CACHE INTERNAL "" FORCE)
set(CUSTOM_DEFINITIONS
    QGC_CUSTOM_BUILD
    CUSTOMHEADER="RBRotaPlugin.h"
    CUSTOMCLASS=RBRotaPlugin
    CACHE INTERNAL "" FORCE)
