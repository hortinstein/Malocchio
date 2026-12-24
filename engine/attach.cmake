# Loaded by CMake's project include hook. No source patch or fork required.
function(attach_malocchio)
  if(NOT EMSCRIPTEN)
    message(FATAL_ERROR "Please use emcmake")
  endif()
  target_sources(devilutionx PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/adapter.cpp" "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/perspective.cpp")
  target_sources(devilutionx PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/relay.cpp")
  # Enable the stock network lock without linking TCP or ZeroTier.
  set_property(SOURCE "${CMAKE_SOURCE_DIR}/Source/storm/storm_net.cpp" TARGET_DIRECTORY libdevilutionx APPEND PROPERTY COMPILE_OPTIONS "-UNONET")
  set_property(SOURCE "${CMAKE_SOURCE_DIR}/Source/storm/storm_net.cpp" "${CMAKE_SOURCE_DIR}/Source/nthread.cpp" TARGET_DIRECTORY libdevilutionx APPEND PROPERTY COMPILE_OPTIONS "-include${CMAKE_CURRENT_FUNCTION_LIST_DIR}/network_threads.hpp")
  target_sources(devilutionx PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/observations.cpp")
  target_link_options(devilutionx PRIVATE
    "-Wl,--wrap=_ZN10devilution7NetInitEb"
    "-Wl,--wrap=_ZN10devilution8NetCloseEv"
    "-Wl,--wrap=_ZN10devilution11M_StartKillERNS_7MonsterERKNS_6PlayerE"
    "-Wl,--wrap=_ZN10devilution15M_SyncStartKillERNS_7MonsterENS_7PointOfIiEERKNS_6PlayerE"
    "-sPTHREAD_POOL_SIZE=1"
    "-Wl,--wrap=_ZN10devilution16UiSelectProviderEPNS_8GameDataE"
    "-Wl,--wrap=_ZN10devilution3net12abstract_net7MakeNetEm"
    "-Wl,--wrap=_ZN10devilution25plrctrls_after_game_logicEv"
    "-Wl,--wrap=_ZN10devilution18DrawSoftwareCursorERKNS_7SurfaceENS_7PointOfIiEEi"
    "-Wl,--wrap=_ZN10devilution11DrawInfoBoxERKNS_7SurfaceE"
    "-Wl,--wrap=_ZN10devilution11DrawAutomapERKNS_7SurfaceE"
    "-Wl,--wrap=_ZN10devilution18DrawItemNameLabelsERKNS_7SurfaceE"
    "-sASYNCIFY_STACK_SIZE=131072"
    "-sSTACK_SIZE=4194304"
    "-sEXPORTED_RUNTIME_METHODS=FS,addRunDependency,removeRunDependency"
  )
endfunction()
cmake_language(DEFER CALL attach_malocchio)
