if(NOT EXISTS "${VST3_SDK_DIR}/CMakeLists.txt")
  message(FATAL_ERROR "VST3_SDK_DIR に SDK の場所を渡す(tools/fetch-sdk.sh で取得)")
endif()

set(SMTG_ENABLE_VST3_PLUGIN_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SMTG_ENABLE_VST3_HOSTING_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SMTG_ENABLE_VSTGUI_SUPPORT ON CACHE BOOL "" FORCE)
set(SMTG_CREATE_PLUGIN_LINK OFF CACHE BOOL "" FORCE)
set(SMTG_RUN_VST_VALIDATOR OFF CACHE BOOL "" FORCE)
set(SMTG_USE_STATIC_CRT ON CACHE BOOL "" FORCE)
# ビルド環境にある別の expat を VSTGUI が拾わないよう、同梱のものに固定する
set(CMAKE_DISABLE_FIND_PACKAGE_EXPAT ON)
# 既定は VST のロゴ。使用規定の対象なので自前のものにする
set(SMTG_PACKAGE_ICON_PATH "${CMAKE_CURRENT_SOURCE_DIR}/resource/plugin.ico")
# SYSTEM: 自前のコードだけを /W4 /WX にし、SDK のヘッダーの警告は出さない
add_subdirectory("${VST3_SDK_DIR}" vst3sdk SYSTEM)
smtg_enable_vst3_sdk()

# SDK は .cpp をプラグイン側でコンパイルさせるので、自前の警告設定から分ける
add_library(rpf_single_component STATIC
  "${VST3_SDK_DIR}/public.sdk/source/vst/vstsinglecomponenteffect.cpp")
target_link_libraries(rpf_single_component PUBLIC sdk)

# プラグイン本体とテストで同じものを使う
add_library(rpf_plugin STATIC
  ids.h host_policy.h plugin.h plugin.cpp plugin_tones.cpp plugin_state.h
  process_block.h process_block.cpp state.h state.cpp
  tone_link.h tone_link.cpp tone_params.h tone_params.cpp
  gui/canvas.h gui/canvas.cpp gui/clipboard.h gui/clipboard.cpp gui/draw.h gui/draw.cpp
  gui/editor.h gui/editor.cpp
  gui/fm_views.h gui/fm_views.cpp gui/layout_generated.h
  gui/value_entry.h gui/value_entry.cpp gui/views.h gui/views.cpp
  gui/voice_list.h gui/voice_list.cpp)
target_include_directories(rpf_plugin PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(rpf_plugin PUBLIC rpf_core rpf_single_component vstgui_support imm32)

smtg_add_vst3plugin(Retro-PC-FM factory.cpp)
target_link_libraries(Retro-PC-FM PRIVATE rpf_plugin)
target_compile_definitions(Retro-PC-FM PRIVATE RPF_VERSION="${PROJECT_VERSION}")
smtg_target_add_plugin_resources(Retro-PC-FM RESOURCES resource/editor.uidesc)

add_library(rpf_module_loader STATIC
  "${VST3_SDK_DIR}/public.sdk/source/vst/hosting/module_win32.cpp")
target_link_libraries(rpf_module_loader PUBLIC sdk_hosting)

add_library(rpf_memory_stream STATIC "${VST3_SDK_DIR}/public.sdk/source/common/memorystream.cpp")
target_link_libraries(rpf_memory_stream PUBLIC sdk_common)

set(test_support tests/main.cpp tests/host.h
  "${PROJECT_SOURCE_DIR}/core/tests/alloc_counter.h"
  "${PROJECT_SOURCE_DIR}/core/tests/alloc_counter.cpp")
# 接続部だけのテスト。fake_synth.cpp の rpf::Synth が、rpf_core のものより先に選ばれる
add_executable(rpf_plugin_unit_tests ${test_support}
  tests/fake_synth.h tests/fake_synth.cpp tests/test_clipboard.cpp
  tests/test_register.cpp tests/test_process.cpp tests/test_state.cpp tests/test_tones.cpp)
# 本物の中核とつないだテスト。クリップボードは fake_clipboard.cpp のものが、同じように先に選ばれる
add_executable(rpf_plugin_tests ${test_support}
  tests/fake_clipboard.h tests/fake_clipboard.cpp
  tests/gui_host.h tests/test_gui.cpp tests/test_gui_entry.cpp tests/test_gui_voice.cpp
  tests/test_plugin.cpp tests/test_round_trip.cpp tests/test_sound.cpp)
target_link_libraries(rpf_plugin_tests PRIVATE rpf_module_loader)
foreach(t rpf_plugin_unit_tests rpf_plugin_tests)
  target_link_libraries(${t} PRIVATE rpf_plugin sdk_hosting rpf_memory_stream)
  target_include_directories(${t} PRIVATE "${PROJECT_SOURCE_DIR}/core/tests")
  target_include_directories(${t} SYSTEM PRIVATE "${PROJECT_SOURCE_DIR}/third_party/doctest")
  target_compile_definitions(${t} PRIVATE RPF_RESOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/resource")
endforeach()
get_target_property(bundle Retro-PC-FM SMTG_PLUGIN_PACKAGE_PATH)
target_compile_definitions(rpf_plugin_tests PRIVATE RPF_BUNDLE="${bundle}")
# できあがったバンドルも読み込んで試す
add_dependencies(rpf_plugin_tests Retro-PC-FM)
add_test(NAME plugin COMMAND rpf_plugin_tests)
add_test(NAME plugin_unit COMMAND rpf_plugin_unit_tests)

if(MSVC)
  foreach(t rpf_plugin Retro-PC-FM rpf_plugin_unit_tests rpf_plugin_tests)
    target_compile_options(${t} PRIVATE /W4 /WX /utf-8)
  endforeach()
endif()
