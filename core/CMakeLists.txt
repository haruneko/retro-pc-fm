# ファイルを足したら自動で入る。一覧を書かないので、並行して作ってもここを直さなくてよい
file(GLOB RPF_CORE_SOURCES CONFIGURE_DEPENDS src/*.cpp src/*.h include/rpf/*.h)
file(GLOB RPF_CORE_TESTS CONFIGURE_DEPENDS tests/*.cpp tests/*.h)

# 写したコードなので、自前の警告設定から分ける
set(RPF_YMFM_DIR ${PROJECT_SOURCE_DIR}/third_party/ymfm)
add_library(rpf_ymfm STATIC
  ${RPF_YMFM_DIR}/ymfm_opn.cpp ${RPF_YMFM_DIR}/ymfm_ssg.cpp ${RPF_YMFM_DIR}/ymfm_adpcm.cpp)
target_include_directories(rpf_ymfm SYSTEM INTERFACE ${RPF_YMFM_DIR})

add_library(rpf_core STATIC ${RPF_CORE_SOURCES})
target_include_directories(rpf_core PUBLIC include PRIVATE src)
target_link_libraries(rpf_core PRIVATE rpf_ymfm)

add_executable(rpf_core_tests ${RPF_CORE_TESTS})
target_link_libraries(rpf_core_tests PRIVATE rpf_core rpf_ymfm)
target_include_directories(rpf_core_tests PRIVATE src)
target_include_directories(rpf_core_tests SYSTEM PRIVATE ${PROJECT_SOURCE_DIR}/third_party/doctest)
# ファイルごとに分け、ctest --parallel で並列に走るようにする
foreach(f ${RPF_CORE_TESTS})
  get_filename_component(name ${f} NAME_WE)
  if(name MATCHES "^test_")
    add_test(NAME ${name} COMMAND rpf_core_tests "--source-file=*${name}.cpp")
  endif()
endforeach()

foreach(t rpf_core rpf_core_tests)
  if(MSVC)
    target_compile_options(${t} PRIVATE /W4 /WX /utf-8)
  else()
    target_compile_options(${t} PRIVATE -Wall -Wextra -Werror)
  endif()
endforeach()
if(RPF_SANITIZE AND NOT MSVC)
  foreach(t rpf_ymfm rpf_core rpf_core_tests)
    target_compile_options(${t} PRIVATE -fsanitize=address,undefined -fno-sanitize-recover=all)
    target_link_options(${t} PRIVATE -fsanitize=address,undefined)
  endforeach()
endif()
