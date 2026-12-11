set(COMMON_INCLUDES
    ${OT_PUBLIC_INCLUDES}
    ${TI_PUBLIC_INCLUDES}
    ${PROJECT_SOURCE_DIR}/openthread/examples/platforms
    ${PROJECT_SOURCE_DIR}/openthread/src/core
    ${PROJECT_SOURCE_DIR}/src
    ${PROJECT_BINARY_DIR}/src/syscfg
    ${TI_SIMPLELINK_SDK_DIR}/source/ti/posix/gcc
    ${TI_SIMPLELINK_SDK_DIR}/source/ti/posix/freertos
    ${TI_SIMPLELINK_SDK_DIR}/kernel/freertos
    ${PROJECT_SOURCE_DIR}/third_party/freertos/repo/include
    ${PROJECT_SOURCE_DIR}/third_party/freertos/repo/portable/GCC/ARM_CM33_NTZ/non_secure
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/oad
    ${CMAKE_CURRENT_SOURCE_DIR}/utils
)

option(OT_UAPP_SELFTEST "Enable UAPP OAD self-tests" OFF)

set(COMMON_SOURCES
    main.c
    freertos_main.c
    uapp.c
    otstack.c
    oad/oad.c
    oad/oad_storage.c
    utils/debug.c
    ${PROJECT_SOURCE_DIR}/src/otsupport/otrtosapi.c
)

if(TI_SIMPLELINK_KERNEL STREQUAL "freertos")
else()
    message(FATAL_ERROR "Unsupported TI_SIMPLELINK_KERNEL: ${TI_SIMPLELINK_KERNEL}")
endif()

if(OT_MTD)
    include(mtd.cmake)
endif()
