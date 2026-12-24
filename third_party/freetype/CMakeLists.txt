# SPDX-License-Identifier: MIT
include(ExternalProject)
if(POLICY CMP0225)
	cmake_policy(SET CMP0225 NEW)
endif()

set(version 2.14.2+dfsg)
set(revision ${version}-1ubuntu0.2)
set(archive https://security.ubuntu.com/ubuntu/pool/main/f/freetype)
set(dist "${CMAKE_CURRENT_BINARY_DIR}/dist")
set(source "${CMAKE_CURRENT_BINARY_DIR}/source")
set(binary "${CMAKE_CURRENT_BINARY_DIR}/build")
file(MAKE_DIRECTORY "${source}/include" "${binary}/include")
set(options)
foreach(dep HARFBUZZ PNG BZIP2 ZLIB BROTLI)
	list(APPEND options -DFT_DISABLE_${dep}=ON)
endforeach()

ExternalProject_Add(fw89_freetype_build
	SOURCE_DIR "${source}" BINARY_DIR "${binary}"
	DOWNLOAD_COMMAND "${CMAKE_COMMAND}"
		"-Ddist=${dist}" "-Darchive=${archive}" "-Dversion=${version}" "-Drevision=${revision}"
		"-Dsource=${source}" -P "${CMAKE_CURRENT_SOURCE_DIR}/prepare.cmake"
	PATCH_COMMAND ""
	CMAKE_ARGS -DCMAKE_TOOLCHAIN_FILE=${CMAKE_TOOLCHAIN_FILE} -DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}
		-DCMAKE_BUILD_TYPE=MinSizeRel -DBUILD_SHARED_LIBS=OFF ${options}
	BUILD_COMMAND "${CMAKE_COMMAND}" --build <BINARY_DIR> --target freetype
	BUILD_BYPRODUCTS "${binary}/libfreetype.a"
	INSTALL_COMMAND ""
	EXCLUDE_FROM_ALL TRUE)

add_library(fw89_freetype STATIC IMPORTED GLOBAL)
set_target_properties(fw89_freetype PROPERTIES
	IMPORTED_LOCATION "${binary}/libfreetype.a"
	INTERFACE_INCLUDE_DIRECTORIES "${binary}/include;${source}/include")
add_dependencies(fw89_freetype fw89_freetype_build)
