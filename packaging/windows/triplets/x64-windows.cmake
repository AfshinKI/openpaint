# SPDX-License-Identifier: GPL-3.0-or-later
set(VCPKG_TARGET_ARCHITECTURE x64)
set(VCPKG_CRT_LINKAGE dynamic)
set(VCPKG_LIBRARY_LINKAGE dynamic)
set(VCPKG_BUILD_TYPE release)
set(VCPKG_PLATFORM_TOOLSET v143)
get_filename_component(OPENPAINT_PACKAGE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
set(VCPKG_C_FLAGS "/experimental:deterministic /pathmap:${OPENPAINT_PACKAGE_ROOT}=.")
set(VCPKG_CXX_FLAGS "${VCPKG_C_FLAGS}")
# Keep the embedded PDB reference independent of the build machine.
set(VCPKG_LINKER_FLAGS "/PDBALTPATH:%_PDB%")
