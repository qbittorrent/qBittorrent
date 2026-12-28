add_library(qbt_webui STATIC
    # headers
    api/apicontroller.h
    api/apierror.h
    api/apistatus.h
    api/appcontroller.h
    api/clientdatacontroller.h
    api/logcontroller.h
    api/rsscontroller.h
    api/searchcontroller.h
    api/synccontroller.h
    api/torrentcreatorcontroller.h
    api/torrentscontroller.h
    api/transfercontroller.h
    api/serialize/serialize_torrent.h
    clientdatastorage.h
    requestorigin.h
    searchjobmanager.h
    translationutils.h
    webapplication.h
    websession.h
    webui.h

    # sources
    api/apicontroller.cpp
    api/apierror.cpp
    api/appcontroller.cpp
    api/clientdatacontroller.cpp
    api/logcontroller.cpp
    api/rsscontroller.cpp
    api/searchcontroller.cpp
    api/synccontroller.cpp
    api/torrentcreatorcontroller.cpp
    api/torrentscontroller.cpp
    api/transfercontroller.cpp
    api/serialize/serialize_torrent.cpp
    clientdatastorage.cpp
    requestorigin.cpp
    searchjobmanager.cpp
    translationutils.cpp
    webapplication.cpp
    websession.cpp
    webui.cpp
)

target_sources(qbt_webui INTERFACE www/webui.qrc)

target_link_libraries(qbt_webui PRIVATE qbt_base)

if (OIDC)
    find_package(Qt6 ${minQt6Version} REQUIRED COMPONENTS NetworkAuth)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(LibJWT REQUIRED IMPORTED_TARGET libjwt>=3.6.1)
    target_sources(qbt_webui PRIVATE oidc.cpp oidc.h)
    target_compile_definitions(qbt_webui PRIVATE QBT_OIDC)
    target_link_libraries(qbt_webui PRIVATE Qt6::NetworkAuth PkgConfig::LibJWT)
endif()
