set(IMOQ_ARCH aarch64 CACHE STRING "Target CPU" FORCE)
if(NOT CMAKE_HOST_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$")
    include("${CMAKE_CURRENT_LIST_DIR}/linux-debian13.cmake")
endif()
