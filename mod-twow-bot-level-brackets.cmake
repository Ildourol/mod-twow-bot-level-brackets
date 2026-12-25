# CMake configuration hook for mod-twow-bot-level-brackets

if(TORTOISE_MODULE_CMAKE_PHASE STREQUAL "POST_TARGETS")

  set(TORTOISE_BLB_TARGET "")
  if(TORTOISE_CURRENT_MODULE_LINKAGE STREQUAL "static")
    if(TARGET modules)
      set(TORTOISE_BLB_TARGET modules)
    endif()
  elseif(TORTOISE_CURRENT_MODULE_LINKAGE STREQUAL "dynamic")
    GetModuleProjectName("${TORTOISE_CURRENT_MODULE}" BLB_MODULE_TARGET)
    if(BLB_MODULE_TARGET AND TARGET "${BLB_MODULE_TARGET}")
      set(TORTOISE_BLB_TARGET "${BLB_MODULE_TARGET}")
    endif()
  endif()

  if(TORTOISE_BLB_TARGET)
    GetPathToModuleSource("${TORTOISE_CURRENT_MODULE}" _blb_source_dir)
    CollectModuleSourceFiles("${_blb_source_dir}" _blb_module_sources)

    set(_blb_module_include_dirs
      "${CMAKE_CURRENT_LIST_DIR}/src"
      "${CMAKE_CURRENT_LIST_DIR}/src/compat"
      "${CMAKE_CURRENT_LIST_DIR}/src/policy"
      "${CMAKE_CURRENT_LIST_DIR}/src/world"
      "${CMAKE_CURRENT_LIST_DIR}/src/scheduling"
      "${CMAKE_CURRENT_LIST_DIR}/src/activities"
      "${CMAKE_CURRENT_LIST_DIR}/src/social"
      "${CMAKE_CURRENT_LIST_DIR}/src/commands"
      "${CMAKE_CURRENT_LIST_DIR}/src/debug"
      "${CMAKE_CURRENT_LIST_DIR}/src/distribution")

    # -------------------------------------------------------------------------
    # 1. Check for TortoiseBots (Native Modular Companion Engine for tortoise-wow)
    # -------------------------------------------------------------------------
    set(TORTOISEBOTS_FOUND FALSE)
    if(NOT DEFINED MODULE_TORTOISEBOTS OR NOT "${MODULE_TORTOISEBOTS}" STREQUAL "disabled")
      set(TORTOISEBOTS_SEARCH_PATHS
        "${CMAKE_SOURCE_DIR}/modules/TortoiseBots"
        "${CMAKE_SOURCE_DIR}/../TortoiseBots"
        "${CMAKE_CURRENT_LIST_DIR}/../TortoiseBots"
      )
      foreach(SEARCH_PATH ${TORTOISEBOTS_SEARCH_PATHS})
        if(EXISTS "${SEARCH_PATH}/runtime/BotManager.h")
          set(TORTOISEBOTS_ROOT "${SEARCH_PATH}")
          set(TORTOISEBOTS_FOUND TRUE)
          break()
        endif()
      endforeach()
    endif()

    # -------------------------------------------------------------------------
    # 2. Check for Legacy PlayerBots (vendored in older cores)
    # -------------------------------------------------------------------------
    set(LEGACY_PLAYERBOTS_FOUND FALSE)
    if(NOT DEFINED MODULE_PLAYERBOTS OR NOT "${MODULE_PLAYERBOTS}" STREQUAL "disabled")
      if(EXISTS "${CMAKE_SOURCE_DIR}/src/modules/PlayerBots/playerbot/RandomPlayerbotMgr.h")
        set(LEGACY_PLAYERBOTS_ROOT "${CMAKE_SOURCE_DIR}/src/modules/PlayerBots")
        set(LEGACY_PLAYERBOTS_FOUND TRUE)
      endif()
    endif()

    # -------------------------------------------------------------------------
    # 3. Configure includes and preprocessor definitions based on discovered engine
    #    Scope module-only definitions and include paths to this module's sources.
    #    Never touch the shared `modules` target: other modules test
    #    `#if defined(HAVE_TORTOISEBOTS)`, so defining it there changes their build.
    # -------------------------------------------------------------------------
    if(_blb_module_sources)
      if(TORTOISEBOTS_FOUND)
        message(STATUS "mod-twow-bot-level-brackets: Discovered TortoiseBots at ${TORTOISEBOTS_ROOT}")
        set(_blb_compile_definitions
          "HAVE_TORTOISEBOTS=1"
          "MANGOSBOT_ZERO=1"
          "CMANGOS=1")
        set(_blb_module_include_dirs
          ${_blb_module_include_dirs}
          "${TORTOISEBOTS_ROOT}"
          "${TORTOISEBOTS_ROOT}/ai"
          "${TORTOISEBOTS_ROOT}/ai/playerbot"
          "${TORTOISEBOTS_ROOT}/ai/playerbot/strategy"
          "${TORTOISEBOTS_ROOT}/ai/playerbot/strategy/actions"
          "${TORTOISEBOTS_ROOT}/ai/playerbot/strategy/triggers"
          "${TORTOISEBOTS_ROOT}/ai/playerbot/strategy/values"
          "${TORTOISEBOTS_ROOT}/host"
          "${TORTOISEBOTS_ROOT}/runtime"
          "${CMAKE_SOURCE_DIR}/src/game/MapNodes")
        set_source_files_properties(${_blb_module_sources} PROPERTIES
          COMPILE_DEFINITIONS "${_blb_compile_definitions}"
          INCLUDE_DIRECTORIES "${_blb_module_include_dirs}")
      elseif(LEGACY_PLAYERBOTS_FOUND)
        message(STATUS "mod-twow-bot-level-brackets: Discovered Legacy PlayerBots at ${LEGACY_PLAYERBOTS_ROOT}")
        find_package(Boost 1.70 REQUIRED)
        set(_blb_compile_definitions
          "HAVE_LEGACY_PLAYERBOTS=1"
          "CMANGOS=1"
          "MANGOSBOT_ZERO=1"
          "ENABLE_PLAYERBOTS=1")
        set(_blb_module_include_dirs
          ${_blb_module_include_dirs}
          "${LEGACY_PLAYERBOTS_ROOT}"
          "${LEGACY_PLAYERBOTS_ROOT}/playerbot"
          "${LEGACY_PLAYERBOTS_ROOT}/playerbot/strategy"
          "${LEGACY_PLAYERBOTS_ROOT}/playerbot/strategy/actions"
          "${LEGACY_PLAYERBOTS_ROOT}/playerbot/strategy/triggers"
          "${LEGACY_PLAYERBOTS_ROOT}/playerbot/strategy/values"
          "${CMAKE_SOURCE_DIR}/src/game/MapNodes"
          ${Boost_INCLUDE_DIRS})
        set_source_files_properties(${_blb_module_sources} PROPERTIES
          COMPILE_DEFINITIONS "${_blb_compile_definitions}"
          INCLUDE_DIRECTORIES "${_blb_module_include_dirs}")
      else()
        message(STATUS "mod-twow-bot-level-brackets: No PlayerBots engine found; enabling Generic Headless Session Mode.")
        set(_blb_compile_definitions "HAVE_GENERIC_HEADLESS_BOTS=1")
        set_source_files_properties(${_blb_module_sources} PROPERTIES
          COMPILE_DEFINITIONS "${_blb_compile_definitions}"
          INCLUDE_DIRECTORIES "${_blb_module_include_dirs}")
      endif()
    endif()

    target_compile_features("${TORTOISE_BLB_TARGET}" PRIVATE cxx_std_17)

    unset(TORTOISE_BLB_TARGET)
    unset(BLB_MODULE_TARGET)
    unset(_blb_source_dir)
    unset(_blb_module_sources)
    unset(_blb_module_include_dirs)
    unset(_blb_compile_definitions)
    unset(TORTOISEBOTS_FOUND)
    unset(TORTOISEBOTS_ROOT)
    unset(TORTOISEBOTS_SEARCH_PATHS)
    unset(LEGACY_PLAYERBOTS_FOUND)
    unset(LEGACY_PLAYERBOTS_ROOT)
    unset(SEARCH_PATH)
  endif()

endif()
