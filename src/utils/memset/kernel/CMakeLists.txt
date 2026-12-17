include(${PROJECT_SOURCE_DIR}/cmake/kernel_config.cmake)

set(OPS_PROJECT_ROOT_DIR "$ENV{CODE_ROOT}")
set(MKI_SCRIPT_DIR "$ENV{SCRIPT_DIR}")
set(OPS_THIRD_PARTY_DIR "$ENV{THIRD_PARTY_DIR}")

include_directories(
    ${PROJECT_SOURCE_DIR}/3rdparty/securec/include
)

link_directories(
    $ENV{CODE_ROOT}/lib
    ${ASCEND_DRIVER_DIR}/lib64/common
    $ENV{ASCEND_HOME_PATH}/lib64
)

set(BUILD_MemsetOperation_MemsetKernel_ascend310p ON)
set(BUILD_MemsetOperation_MemsetKernel_ascend910b ON)

# Keep legacy target lists without ascend950 usable with older toolkits.
set(memset_config_dir "$ENV{BUILD_CONFIG_DIR}")
if(NOT memset_config_dir)
    set(memset_config_dir "${PROJECT_SOURCE_DIR}/configs")
endif()
set(memset_config "${memset_config_dir}/build_config.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${memset_config}")
file(READ "${memset_config}" memset_targets)
string(JSON targets GET "${memset_targets}" targets)
string(JSON BUILD_MemsetOperation_MemsetKernel_ascend950 ERROR_VARIABLE target_error GET "${targets}" ascend950)
if(target_error)
    set(BUILD_MemsetOperation_MemsetKernel_ascend950 OFF)
endif()

set(op_name MemsetOperation)

add_kernel(memory_set ascend310p vector
    memset.cc MemsetKernel)

add_kernel(memory_set ascend910b vector
    memset.cc MemsetKernel)

add_kernel(memory_set ascend950 vector
    memset.cc MemsetKernel)
