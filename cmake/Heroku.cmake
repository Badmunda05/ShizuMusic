# The custom buildpack installs the NTgCalls archive and registers its runtime library path.
set(NTG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/.heroku/cpp/ntgcalls")
set(_deps "${CMAKE_CURRENT_BINARY_DIR}/heroku-deps")
file(MAKE_DIRECTORY "${_deps}")
function(shizu_archive url name sha)
  file(DOWNLOAD "${url}" "${_deps}/${name}" TLS_VERIFY ON TIMEOUT 300
       EXPECTED_HASH "SHA256=${sha}")
  file(ARCHIVE_EXTRACT INPUT "${_deps}/${name}" DESTINATION "${_deps}")
endfunction()

set(CPPGRAM_DIR "${_deps}/cppgram-2.0.0")
if(NOT EXISTS "${CPPGRAM_DIR}/VERSION")
  shizu_archive("https://github.com/Badmunda05/cppgram/releases/download/v2.0.0/cppgram-2.0.0-20261231-source.zip"
    sdk.zip 9b529d8808da292cf8f2d1c1cd469149a324b19ec9cb4a2876ca5cb541862230)
endif()

# CppGram requires a 3.6.x CMake package. Build a static copy for heroku-24.
set(_tls "${_deps}/tls")
if(NOT EXISTS "${_tls}/installed")
  shizu_archive("https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-3.6.8/mbedtls-3.6.8.tar.bz2"
    tls.tar.bz2 bc54b818e87f49c0b3281dd85d24adaede0e63b4e822e3fbd49c005a38b9595b)
  execute_process(COMMAND "${CMAKE_COMMAND}" -S "${_deps}/mbedtls-3.6.8" -B "${_deps}/tls-build"
    "-DCMAKE_INSTALL_PREFIX=${_tls}" -DCMAKE_BUILD_TYPE=MinSizeRel -DENABLE_PROGRAMS=OFF
    -DENABLE_TESTING=OFF -DUSE_SHARED_MBEDTLS_LIBRARY=OFF -DUSE_STATIC_MBEDTLS_LIBRARY=ON
    COMMAND_ERROR_IS_FATAL ANY)
  execute_process(COMMAND "${CMAKE_COMMAND}" --build "${_deps}/tls-build" --target install --parallel 2
    COMMAND_ERROR_IS_FATAL ANY)
  file(TOUCH "${_tls}/installed")
endif()
list(PREPEND CMAKE_PREFIX_PATH "${_tls}")
