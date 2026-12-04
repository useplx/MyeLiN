add_library(mln_package STATIC
  package.cpp
  metadata.cpp
)
target_include_directories(mln_package PUBLIC
  $<BUILD_INTERFACE:${MLN_ROOT}/include>
  $<INSTALL_INTERFACE:include>
)
target_compile_features(mln_package PUBLIC cxx_std_23)
set_target_properties(mln_package PROPERTIES EXPORT_NAME package)
add_library(MyeLiN::package ALIAS mln_package)

if(MLN_ENABLE_PINF_PLUGIN)
  if(NOT TARGET pinf::pinf)
    find_package(pinf CONFIG REQUIRED)
  endif()
endif()

if(MLN_BUILD_FUZZERS)
  target_compile_options(mln_package PRIVATE -fsanitize=fuzzer-no-link)
  add_executable(mln_package_fuzzer fuzz/package_fuzzer.cpp)
  target_link_libraries(mln_package_fuzzer PRIVATE mln_package)
  target_compile_options(mln_package_fuzzer PRIVATE -fsanitize=fuzzer)
  target_link_options(mln_package_fuzzer PRIVATE -fsanitize=fuzzer)
endif()

install(
  TARGETS mln_package
  EXPORT MyeLiNTargets
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

if(MLN_BUILD_RUNTIME)
  find_package(Threads REQUIRED)

if(MLN_NATIVE_ONLY_RUNTIME)
  add_library(mln_runtime SHARED
    native_only.cpp
    native_registry.cpp
    library.cpp
  )
  target_link_libraries(mln_runtime PUBLIC mln_package mln_sdk)
  if(MLN_ENABLE_PINF_PLUGIN)
    target_link_libraries(mln_runtime PUBLIC pinf::pinf)
  endif()
  target_compile_definitions(mln_runtime PRIVATE MLN_RUNTIME_BUILD=1)
  if(MLN_ENABLE_PINF_PLUGIN)
    target_compile_definitions(mln_runtime PRIVATE MLN_ENABLE_PINF_PLUGIN=1)
  endif()
  target_include_directories(mln_runtime PUBLIC
    $<BUILD_INTERFACE:${MLN_ROOT}/include>
    $<INSTALL_INTERFACE:include>
  )
else()
  add_library(mln_runtime SHARED
    c_api.cpp
    configuration.cpp
    memory.cpp
    runtime.cpp
    symbols.cpp
    native_registry.cpp
    driver_registry.cpp
    external_driver.cpp
    library.cpp
    cuda_context.cpp
  )
  target_link_libraries(mln_runtime PUBLIC mln_package mln_sdk)
  if(MLN_ENABLE_PINF_PLUGIN)
    target_link_libraries(mln_runtime PUBLIC pinf::pinf)
  endif()
  target_compile_definitions(mln_runtime PRIVATE MLN_RUNTIME_BUILD=1)
  if(MLN_ENABLE_PINF_PLUGIN)
    target_compile_definitions(mln_runtime PRIVATE MLN_ENABLE_PINF_PLUGIN=1)
  endif()

  # Headers publicos do MyeLiN.
  target_include_directories(mln_runtime PUBLIC
    $<BUILD_INTERFACE:${MLN_ROOT}/include>
    $<INSTALL_INTERFACE:include>
  )

  target_include_directories(mln_runtime PRIVATE
    ${MLN_ROOT}/src/sdk
    ${MLN_ROOT}/third_party/tomlplusplus/include
  )

  target_include_directories(mln_runtime SYSTEM PRIVATE
    ${MLN_ROOT}/third_party/iree/runtime/src
  )

  # IREE e um detalhe privado da implementacao do Runtime.
  target_link_libraries(mln_runtime PRIVATE
    iree_runtime_runtime
    iree_hal_hal
    iree_hal_utils_profile_file
    iree_io_formats_safetensors_safetensors
    iree_io_formats_irpa_irpa
    iree_io_formats_parser_registry
    iree_modules_io_parameters_parameters
    iree_io_parameter_index_provider
    iree_hal_drivers_local_task_task_driver
    iree_hal_local_local
    iree_hal_drivers_drivers
    iree_task_api
  )

  # A ponte Wasm usa Wasmtime internamente.
  find_path(WASMTIME_INCLUDE_DIR wasmtime.hh REQUIRED)
  find_library(WASMTIME_LIB wasmtime REQUIRED)
  target_include_directories(mln_runtime SYSTEM PRIVATE ${WASMTIME_INCLUDE_DIR})
  target_link_libraries(mln_runtime PRIVATE
    ${WASMTIME_LIB}
    Threads::Threads
    ${CMAKE_DL_LIBS}
  )
endif()

  target_compile_features(mln_runtime PUBLIC cxx_std_23)
  set_target_properties(mln_runtime PROPERTIES
    EXPORT_NAME runtime
    VERSION ${PROJECT_VERSION}
    SOVERSION 1
  )
  add_library(MyeLiN::runtime ALIAS mln_runtime)

  install(
    TARGETS mln_runtime
    EXPORT MyeLiNTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
  )
endif()

if(MLN_BUILD_TESTS AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests")
  add_executable(mln_weights_test tests/weights_test.cpp)
  target_include_directories(mln_weights_test PRIVATE ${MLN_ROOT}/include)
  target_link_libraries(mln_weights_test PRIVATE mln_sdk)
  target_compile_features(mln_weights_test PRIVATE cxx_std_23)

  set(MLN_PINF_TEST_ARTIFACT "" CACHE FILEPATH "Mixed PINF counter fixture for the .mln integration test")
  if(MLN_PINF_TEST_ARTIFACT)
    find_package(pinf CONFIG REQUIRED)
    add_executable(mln_pinf_test tests/pinf_test.cpp)
    target_link_libraries(mln_pinf_test PRIVATE mln_package pinf::pinf)
    add_test(NAME mln_pinf COMMAND mln_pinf_test
      "${MLN_PINF_TEST_ARTIFACT}" "${CMAKE_CURRENT_BINARY_DIR}/pinf-test.mln")
  endif()

  if(MLN_ENABLE_PINF_PLUGIN)
    add_executable(mln_pinf_codec_test tests/pinf_codec_test.cpp)
    target_link_libraries(mln_pinf_codec_test PRIVATE mln_package pinf::pinf)
    target_compile_features(mln_pinf_codec_test PRIVATE cxx_std_23)
    add_test(NAME mln_pinf_codec COMMAND mln_pinf_codec_test)

    if(MLN_BUILD_RUNTIME)
      add_library(mln_native_pinf_fixture MODULE
        tests/native_pinf_fixture.cpp
        ${MLN_ROOT}/src/sdk/native/pinf.cpp)
      target_link_libraries(mln_native_pinf_fixture PRIVATE mln_sdk pinf::pinf)
      target_compile_definitions(mln_native_pinf_fixture PRIVATE MLN_NATIVE_BUILD=1)
      target_compile_features(mln_native_pinf_fixture PRIVATE cxx_std_23)
      set_target_properties(mln_native_pinf_fixture PROPERTIES PREFIX "")

      add_executable(mln_native_pinf_test tests/native_pinf_test.cpp)
      target_include_directories(mln_native_pinf_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
      target_compile_definitions(mln_native_pinf_test PRIVATE MLN_ENABLE_PINF_PLUGIN=1)
      target_link_libraries(mln_native_pinf_test PRIVATE mln_runtime pinf::pinf)
      target_compile_features(mln_native_pinf_test PRIVATE cxx_std_23)
      add_test(NAME mln_native_pinf COMMAND mln_native_pinf_test
        $<TARGET_FILE:mln_native_pinf_fixture>
        ${CMAKE_CURRENT_BINARY_DIR}/native-pinf-test.pinf)

    endif()
  endif()

  if(MLN_BUILD_RUNTIME)
    add_library(mln_native_legacy_fixture MODULE tests/native_legacy_fixture.cpp)
    target_include_directories(mln_native_legacy_fixture PRIVATE ${MLN_ROOT}/include)
    target_compile_features(mln_native_legacy_fixture PRIVATE cxx_std_23)
    set_target_properties(mln_native_legacy_fixture PROPERTIES PREFIX "")

    add_executable(mln_native_legacy_test tests/native_legacy_test.cpp)
    target_include_directories(mln_native_legacy_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    if(MLN_ENABLE_PINF_PLUGIN)
      target_compile_definitions(mln_native_legacy_test PRIVATE MLN_ENABLE_PINF_PLUGIN=1)
    endif()
    target_link_libraries(mln_native_legacy_test PRIVATE mln_runtime)
    target_compile_features(mln_native_legacy_test PRIVATE cxx_std_23)
    add_test(NAME mln_native_legacy COMMAND mln_native_legacy_test
      $<TARGET_FILE:mln_native_legacy_fixture>)
  endif()

  add_executable(mln_package_test tests/package_test.cpp)
  target_link_libraries(mln_package_test PRIVATE mln_package)
  target_compile_features(mln_package_test PRIVATE cxx_std_23)

if(MLN_BUILD_RUNTIME)
  add_executable(mln_runtime_lifetime_test tests/runtime_lifetime_test.cpp)
  target_link_libraries(mln_runtime_lifetime_test PRIVATE mln_runtime)
  target_compile_features(mln_runtime_lifetime_test PRIVATE cxx_std_23)
  add_test(NAME mln_runtime_lifetime COMMAND mln_runtime_lifetime_test)

  add_executable(mln_c_api_test tests/c_api_test.c)
  target_link_libraries(mln_c_api_test PRIVATE mln_runtime)
  add_test(NAME mln_c_api COMMAND mln_c_api_test)

  add_executable(mln_runtime_concurrency_test tests/runtime_concurrency_test.cpp)
  target_link_libraries(mln_runtime_concurrency_test PRIVATE mln_runtime Threads::Threads)
  target_compile_features(mln_runtime_concurrency_test PRIVATE cxx_std_23)
  add_test(NAME mln_runtime_concurrency COMMAND mln_runtime_concurrency_test)

  add_executable(mln_memory_test tests/memory_test.cpp memory.cpp)
  target_include_directories(mln_memory_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_compile_features(mln_memory_test PRIVATE cxx_std_23)
  add_test(NAME mln_memory COMMAND mln_memory_test)

  add_executable(mln_configuration_test tests/configuration_test.cpp)
  target_include_directories(mln_configuration_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(mln_configuration_test PRIVATE mln_runtime)
  target_compile_features(mln_configuration_test PRIVATE cxx_std_23)
  add_test(NAME mln_configuration COMMAND mln_configuration_test)

  add_library(mln_native_entrypoint_fixture MODULE tests/native_entrypoint_fixture.cpp)
  target_link_libraries(mln_native_entrypoint_fixture PRIVATE mln_sdk)
  target_compile_definitions(mln_native_entrypoint_fixture PRIVATE MLN_NATIVE_BUILD=1)
  target_compile_features(mln_native_entrypoint_fixture PRIVATE cxx_std_23)
  set_target_properties(mln_native_entrypoint_fixture PROPERTIES PREFIX "")

  add_executable(mln_native_artifact_test tests/native_artifact_test.cpp)
  target_link_libraries(mln_native_artifact_test PRIVATE mln_runtime)
  target_compile_features(mln_native_artifact_test PRIVATE cxx_std_23)
  add_test(NAME mln_native_artifact COMMAND mln_native_artifact_test
    $<TARGET_FILE:mln_native_entrypoint_fixture>
    ${CMAKE_CURRENT_BINARY_DIR}/native-only.mln)

endif()

add_test(NAME mln_weights COMMAND mln_weights_test)
add_test(NAME mln_package COMMAND mln_package_test
  ${CMAKE_CURRENT_BINARY_DIR}/test-assets.mln)
endif()
