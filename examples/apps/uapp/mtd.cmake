add_executable(ot-uapp-mtd
    ${COMMON_SOURCES}
)

target_include_directories(ot-uapp-mtd PRIVATE ${COMMON_INCLUDES})

if(NOT DEFINED OT_PLATFORM_LIB_MTD)
    set(OT_PLATFORM_LIB_MTD ${OT_PLATFORM_LIB})
endif()

target_link_libraries(ot-uapp-mtd PRIVATE
    ${OT_PLATFORM_LIB_MTD}
    openthread-mtd
    ${OT_PLATFORM_LIB_MTD}
    ${OT_MBEDTLS}
    ot-config-mtd
    ot-config
)

install(TARGETS ot-uapp-mtd
    DESTINATION bin
)

set_target_properties(ot-uapp-mtd
    PROPERTIES
        SUFFIX .out
)

target_compile_definitions(ot-uapp-mtd PRIVATE -DOPENTHREAD_MTD)

if(OT_UAPP_SELFTEST)
    target_compile_definitions(ot-uapp-mtd PRIVATE
        OAD_STORAGE_SELFTEST_HEADER
        OAD_SELFTEST_NVS
    )
endif()
