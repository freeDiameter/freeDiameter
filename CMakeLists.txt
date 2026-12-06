# This file is the source for generating the Makefile for the project, using cmake tool (cmake.org)

# CMake version
CMAKE_MINIMUM_REQUIRED(VERSION 3.10)

# Name of the project
PROJECT("freeDiameter")
SET(CMAKE_C_STANDARD 99)
SET(CMAKE_C_STANDARD_REQUIRED ON)

# Information to display in daemon's help
SET(FD_PROJECT_NAME freeDiameter CACHE STRING "Project name")
SET(FD_PROJECT_BINARY freeDiameterd)
SET(FD_PROJECT_COPYRIGHT "Copyright (c) 2008-2026, WIDE Project (www.wide.ad.jp) and NICT (www.nict.go.jp)")
SET(FD_PROJECT_VENDOR_ID 0 CACHE STRING "Project vendor ID")

# Version of the source code
SET(FD_PROJECT_VERSION_MAJOR 2)
SET(FD_PROJECT_VERSION_MINOR 0)
SET(FD_PROJECT_VERSION_REV 1)

# Version of the API with the library
SET(FD_PROJECT_VERSION_API 14)

# The test framework, using CTest and CDash.
INCLUDE(CTest)

# Location of additional CMake modules
SET(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} "${CMAKE_SOURCE_DIR}/cmake/Modules/")

# The default directories
SET(DEFAULT_CONF_PATH ${CMAKE_INSTALL_PREFIX}/etc/freeDiameter CACHE PATH "Default location of freeDiameter configuration files")

IF (NOT DEFINED LIB_INSTALL_DIR)
SET(LIB_INSTALL_DIR lib CACHE PATH "Default library path name on the system, to accommodate RPM-based systems that use lib64")
ENDIF (NOT DEFINED LIB_INSTALL_DIR)

SET(INSTALL_HEADERS_SUFFIX 		include/freeDiameter 	CACHE PATH "Directory where the headers are installed (relative to CMAKE_INSTALL_PREFIX).")
SET(INSTALL_DAEMON_SUFFIX 		bin 			CACHE PATH "Directory where the daemon binary is installed (relative to CMAKE_INSTALL_PREFIX).")
SET(INSTALL_LIBRARY_SUFFIX 		${LIB_INSTALL_DIR} 			CACHE PATH "Directory where the freeDiameter libraries are installed (relative to CMAKE_INSTALL_PREFIX).")
SET(INSTALL_EXTENSIONS_SUFFIX 	${LIB_INSTALL_DIR}/freeDiameter	CACHE PATH "Directory where the extensions are installed / searched (relative to CMAKE_INSTALL_PREFIX).")
GET_FILENAME_COMPONENT(FD_INSTALL_INCLUDE_ROOT "${INSTALL_HEADERS_SUFFIX}" DIRECTORY)
IF(NOT FD_INSTALL_INCLUDE_ROOT)
	SET(FD_INSTALL_INCLUDE_ROOT ".")
ENDIF()

# All source code should be POSIX 200112L compatible, but some other extensions might be used, so:
ADD_DEFINITIONS(-D_GNU_SOURCE)

# Detect a reentrant DNS resolver API and the resolver library it needs.
# Keep the compile definition global because test_discovery_dns compiles
# discovery_dns.c directly instead of linking it from libfdcore.
INCLUDE(CheckCSourceCompiles)
SET(_FD_DISC_RESOLV_SOURCE "
#include <sys/types.h>
#include <netinet/in.h>
#include <arpa/nameser.h>
#include <netdb.h>
#include <resolv.h>
#include <stdlib.h>
int main(void)
{
	res_state state = calloc(1, sizeof(*state));
	unsigned char answer[512];
	if (!state)
		return 1;
	if (res_ninit(state) == 0) {
		state->retrans = 1;
		state->retry = 1;
		(void)state->res_h_errno;
		(void)res_nquery(state, \"localhost\", 1, 1, answer, sizeof(answer));
		res_nclose(state);
	}
	free(state);
	return 0;
}")
SET(_FD_DISC_SAVED_REQUIRED_DEFINITIONS "${CMAKE_REQUIRED_DEFINITIONS}")
SET(_FD_DISC_SAVED_REQUIRED_LIBRARIES "${CMAKE_REQUIRED_LIBRARIES}")
SET(CMAKE_REQUIRED_DEFINITIONS ${CMAKE_REQUIRED_DEFINITIONS} -D_GNU_SOURCE)
CHECK_C_SOURCE_COMPILES("${_FD_DISC_RESOLV_SOURCE}" FD_DISC_RES_NQUERY_IN_LIBC)
IF(NOT FD_DISC_RES_NQUERY_IN_LIBC)
	FIND_LIBRARY(DISCOVERY_RESOLV_LIBRARY NAMES resolv)
	IF(DISCOVERY_RESOLV_LIBRARY)
		SET(CMAKE_REQUIRED_LIBRARIES ${_FD_DISC_SAVED_REQUIRED_LIBRARIES}
			${DISCOVERY_RESOLV_LIBRARY})
		CHECK_C_SOURCE_COMPILES("${_FD_DISC_RESOLV_SOURCE}"
			FD_DISC_RES_NQUERY_WITH_LIBRESOLV)
	ENDIF()
ENDIF()
SET(CMAKE_REQUIRED_DEFINITIONS "${_FD_DISC_SAVED_REQUIRED_DEFINITIONS}")
SET(CMAKE_REQUIRED_LIBRARIES "${_FD_DISC_SAVED_REQUIRED_LIBRARIES}")

IF(FD_DISC_RES_NQUERY_IN_LIBC OR FD_DISC_RES_NQUERY_WITH_LIBRESOLV)
	ADD_DEFINITIONS(-DFD_DISC_HAVE_RES_NQUERY=1)
	MESSAGE(STATUS "Diameter DNS discovery: reentrant system resolver available")
ELSE()
	MESSAGE(WARNING "Diameter DNS discovery: no compatible res_ninit/res_nquery/res_nclose resolver; injected DNS queries remain available, system discovery returns ENOTSUP")
ENDIF()

# Set a default build type if none was specified
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  message(STATUS "Setting build type to 'Debug' as none was specified.")
  set(CMAKE_BUILD_TYPE Debug CACHE STRING "Choose the type of build." FORCE)
  # Set the possible values of build type for cmake-gui
  set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS "Debug" "Release"
    "MinSizeRel" "RelWithDebInfo" "Profiling" "MaxPerformance" "DebianPackage" "DebugValgrind")
endif()

# Add a "Profiling" build type
# SET(CMAKE_BUILD_TYPE Profiling)
SET(CMAKE_C_FLAGS_PROFILING "-fprofile-arcs -ftest-coverage -fstack-protector -g -Wall")

# Add a "MaxPerformance" build type -- this is very silent...
# SET(CMAKE_BUILD_TYPE MaxPerformance)
SET(CMAKE_C_FLAGS_MAXPERFORMANCE "${CMAKE_C_FLAGS_RELEASE} -DSTRIP_DEBUG_CODE")

# Add a "DebianPackage" build type used when creating the Debian packages
SET(CMAKE_C_FLAGS_DEBIANPACKAGE "${CMAKE_C_FLAGS_RELWITHDEBINFO}")

# Set the "Debug" flags
SET(CMAKE_C_FLAGS_DEBUG "-Wall -g -O0")

# Add a "DebugValgrind" build type used for checking execution with Valgrind tool
SET(CMAKE_C_FLAGS_DEBUGVALGRIND "-Wall -g -O0")

# Set the DEBUG flag for Debug and Profiling builds
IF (CMAKE_BUILD_TYPE MATCHES "Debug|Profiling|DebugValgrind")
  SET(DEBUG 1)
ENDIF (CMAKE_BUILD_TYPE MATCHES "Debug|Profiling|DebugValgrind")

# Build with fatal warnings?
IF (ERRORS_ON_WARNINGS)
  SET(CMAKE_C_FLAGS "-Wall -Werror ${CMAKE_C_FLAGS}")
  SET(CMAKE_REQUIRED_FLAGS "-Wno-error ${CMAKE_REQUIRED_FLAGS}")
ENDIF (ERRORS_ON_WARNINGS)

# some subfolders use yacc and lex parsers
SET(BISON_GENERATE_DEFINES TRUE)
SET(BISON_PREFIX_OUTPUTS TRUE)
FIND_PACKAGE(BISON 3.0 REQUIRED)
INCLUDE(CMakeUserUseBison)
SET(FLEX_PREFIX_OUTPUTS TRUE)
INCLUDE(CMakeUserUseFlex)
IF( NOT BISON_EXECUTABLE OR NOT FLEX_EXECUTABLE )
  MESSAGE( SEND_ERROR "Bison and Flex are required" )
ENDIF( NOT BISON_EXECUTABLE OR NOT FLEX_EXECUTABLE )
# Check that flex is at least 2.5.20 to support bison-bridge
# how to do the check with cmake???

# Add this to workaround an apparent bug in FreeBSD cmake (already defined in Linux)
SET(CMAKE_SHARED_LIBRARY_LINK_C_FLAGS "-rdynamic")

# For Darwin systems
IF(APPLE)
   SET(CMAKE_SHARED_MODULE_CREATE_C_FLAGS "${CMAKE_SHARED_MODULE_CREATE_C_FLAGS} -flat_namespace -undefined dynamic_lookup")
   SET(CMAKE_SHARED_MODULE_CREATE_CXX_FLAGS "${CMAKE_SHARED_MODULE_CREATE_CXX_FLAGS} -flat_namespace -undefined dynamic_lookup")
   GET_FILENAME_COMPONENT(FD_INSTALL_BIN_DIR "${INSTALL_DAEMON_SUFFIX}" ABSOLUTE BASE_DIR "${CMAKE_INSTALL_PREFIX}")
   GET_FILENAME_COMPONENT(FD_INSTALL_LIB_DIR "${INSTALL_LIBRARY_SUFFIX}" ABSOLUTE BASE_DIR "${CMAKE_INSTALL_PREFIX}")
   GET_FILENAME_COMPONENT(FD_INSTALL_EXT_DIR "${INSTALL_EXTENSIONS_SUFFIX}" ABSOLUTE BASE_DIR "${CMAKE_INSTALL_PREFIX}")
   FILE(RELATIVE_PATH FD_BIN_TO_LIB "${FD_INSTALL_BIN_DIR}" "${FD_INSTALL_LIB_DIR}")
   FILE(RELATIVE_PATH FD_EXT_TO_LIB "${FD_INSTALL_EXT_DIR}" "${FD_INSTALL_LIB_DIR}")
ENDIF(APPLE)

# Location for the include files
INCLUDE_DIRECTORIES(include)
INCLUDE_DIRECTORIES(${CMAKE_CURRENT_BINARY_DIR}/include)
SUBDIRS(include/freeDiameter)

# Location for the source code
SUBDIRS(libfdproto)
SUBDIRS(libfdcore)
SUBDIRS(freeDiameterd)

# Extensions (there is no use of freeDiameter without any extension)
SUBDIRS(extensions)

# The unary tests directory
IF ( BUILD_TESTING )
	SUBDIRS(tests)
ENDIF ( BUILD_TESTING )

INCLUDE(CMakePackageConfigHelpers)

configure_package_config_file(freeDiameterConfig.cmake.in
  ${CMAKE_CURRENT_BINARY_DIR}/freeDiameterConfig.cmake
  INSTALL_DESTINATION ${INSTALL_LIBRARY_SUFFIX}/cmake/freeDiameter
  PATH_VARS FD_INSTALL_INCLUDE_ROOT INSTALL_LIBRARY_SUFFIX)
write_basic_package_version_file(
  ${CMAKE_CURRENT_BINARY_DIR}/freeDiameterConfigVersion.cmake
  VERSION ${FD_PROJECT_VERSION_MAJOR}.${FD_PROJECT_VERSION_MINOR}.${FD_PROJECT_VERSION_REV}
  COMPATIBILITY SameMajorVersion)

####
## INSTALL section ##

INSTALL(FILES ${CMAKE_CURRENT_BINARY_DIR}/freeDiameterConfig.cmake
              ${CMAKE_CURRENT_BINARY_DIR}/freeDiameterConfigVersion.cmake
  DESTINATION ${INSTALL_LIBRARY_SUFFIX}/cmake/freeDiameter
  COMPONENT freeDiameter-dev)

INSTALL(EXPORT freeDiameter-targets
  DESTINATION ${INSTALL_LIBRARY_SUFFIX}/cmake/freeDiameter
  COMPONENT freeDiameter-dev)
