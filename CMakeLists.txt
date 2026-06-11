AC_ADD_SCRIPT("${CMAKE_CURRENT_SOURCE_DIR}/src/BattleRoyaleGameManager.cpp")
AC_ADD_SCRIPT("${CMAKE_CURRENT_SOURCE_DIR}/src/BattleRoyaleZoneManager.cpp")
AC_ADD_SCRIPT("${CMAKE_CURRENT_SOURCE_DIR}/src/BattleRoyalePlayerManager.cpp")
AC_ADD_SCRIPT("${CMAKE_CURRENT_SOURCE_DIR}/src/BattleRoyaleLootManager.cpp")
AC_ADD_SCRIPT("${CMAKE_CURRENT_SOURCE_DIR}/src/BattleRoyaleScripts.cpp")
AC_ADD_SCRIPT("${CMAKE_CURRENT_SOURCE_DIR}/src/BattleRoyaleLoader.cpp")

AC_ADD_CONFIG_FILE("${CMAKE_CURRENT_SOURCE_DIR}/conf/mod-makgora.conf.dist")

message(STATUS "Module loaded: mod-makgora")
