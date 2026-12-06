cmake_minimum_required(VERSION 2.8.10...3.22 FATAL_ERROR)

project(twinkle)

set(PRODUCT_VERSION "1.11.0-devel")
set(PRODUCT_DATE    "February 18, 2022")
# Add -DDEBUG for non-release builds, or uCommon will unilaterally define NDEBUG
# (https://lists.gnu.org/archive/html/bug-commoncpp/2019-12/msg00000.html)
set_directory_properties(PROPERTIES
	COMPILE_DEFINITIONS $<$<OR:$<CONFIG:>,$<CONFIG:Debug>>:DEBUG>)

include(CMakeDependentOption)

# Qt 6 requires C++17; everything else only needs C++11
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

OPTION(WITH_ZRTP		"Enable ZRTP encrypted calls" OFF)
OPTION(WITH_SPEEX		"Enable the Speex codec" OFF)
OPTION(WITH_ILBC		"Enable the iLBC codec" OFF)
OPTION(WITH_ALSA		"Enable ALSA support" ON)
OPTION(WITH_QT			"Enable Qt GUI" ON)
set(QT_MAJOR_VERSION 6 CACHE STRING "Qt major version to build the GUI with (5 or 6)")
# Backwards compatibility with the old WITH_QT5 option
if (DEFINED WITH_QT5)
	message(DEPRECATION "WITH_QT5 is deprecated; use WITH_QT and QT_MAJOR_VERSION instead")
	set(WITH_QT ${WITH_QT5})
	if (WITH_QT5)
		set(QT_MAJOR_VERSION 5)
	endif ()
endif ()
CMAKE_DEPENDENT_OPTION(WITH_DIAMONDCARD	"Enable Diamondcard integration" ON "WITH_QT" OFF)
CMAKE_DEPENDENT_OPTION(WITH_DBUS "Enable use of QtDBus (GUI only)" ON "WITH_QT" OFF)
CMAKE_DEPENDENT_OPTION(WITH_AKONADI "Enable Akonadi support" OFF WITH_QT OFF)
OPTION(WITH_G729		"Enable G.729A support" OFF)
OPTION(WITH_GSM			"Use external GSM library" OFF)
OPTION(WITH_AMR			"Enable AMR-NB and AMR-WB codecs" OFF)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_LIST_DIR}/cmake")

include (CheckCXX11Regex)
check_cxx11_regex(HAVE_CXX11_REGEX)
if (HAVE_CXX11_REGEX)
	message(STATUS "C++11 regular expressions OK")
else (HAVE_CXX11_REGEX)
	message(FATAL_ERROR "C++11 regular expressions not supported!")
endif (HAVE_CXX11_REGEX)

# Link against libatomic and libresolv on systems where they are present (e.g.
# Linux), but not on systems that do not make use of them (e.g. FreeBSD).

# Debian annoyingly does not ship a libatomic.so symlink, so we need to add
# libatomic.so.1 to the list.  (https://bugs.debian.org/1010728)
find_library(HAVE_LIBATOMIC NAMES atomic libatomic.so.1)
if (HAVE_LIBATOMIC)
	set(ATOMIC_LIBRARY ${HAVE_LIBATOMIC})
	message(STATUS "libatomic: ${ATOMIC_LIBRARY}")
endif (HAVE_LIBATOMIC)

find_library(HAVE_LIBRESOLV resolv)
if (HAVE_LIBRESOLV)
	set(RESOLV_LIBRARY ${HAVE_LIBRESOLV})
	message(STATUS "libresolv: ${RESOLV_LIBRARY}")
endif (HAVE_LIBRESOLV)

include (CheckIncludeFile)
include (CheckIncludeFiles)
include (CheckSymbolExists)
include (CMakePushCheckState)
include (CheckCXXSourceCompiles)
include (TestBigEndian)

find_package(LibXml2 REQUIRED)
find_package(LibMagic REQUIRED)
find_package(LibSndfile REQUIRED)
find_package(Readline REQUIRED)
find_package(BISON REQUIRED)
find_package(FLEX REQUIRED)
find_package(Ucommon REQUIRED)
find_package(Commoncpp REQUIRED)
find_package(Ccrtp REQUIRED)

include_directories(
	${LIBXML2_INCLUDE_DIR}
	${LibMagic_INCLUDE_DIR}
	${LIBSNDFILE_INCLUDE_DIR}
	${Readline_INCLUDE_DIR}
	${UCOMMON_INCLUDE_DIR}
	${COMMONCPP_INCLUDE_DIR}
	${CCRTP_INCLUDE_DIR}
)

if (WITH_QT)
	if (NOT QT_MAJOR_VERSION MATCHES "^[56]$")
		message(FATAL_ERROR "QT_MAJOR_VERSION must be 5 or 6, not '${QT_MAJOR_VERSION}'")
	endif ()

	set(QT_COMPONENTS Widgets Quick LinguistTools)
	if (WITH_DBUS)
		list(APPEND QT_COMPONENTS DBus)
		set(HAVE_DBUS TRUE)
	endif (WITH_DBUS)

	if (QT_MAJOR_VERSION EQUAL 6)
		set(CMAKE_CXX_STANDARD 17)
		find_package(Qt6 6.2 REQUIRED COMPONENTS ${QT_COMPONENTS})
	else ()
		set(CMAKE_CXX_STANDARD 11)
		# 5.15 is the first release with version-less targets and commands
		find_package(Qt5 5.15 REQUIRED COMPONENTS ${QT_COMPONENTS})
	endif ()
	message(STATUS "Qt ${Qt${QT_MAJOR_VERSION}_VERSION} OK")

	# Qt requires PIC, and while its CMake package will make sure to enable
	# it for src/gui, we need to do so for libtwinkle as well, since both
	# will be linked into the final executable.  As this point, it's just
	# easier to flip the switch for the whole project; any performance loss
	# in twinkle-console will not likely be noticed by anyone.  :-)
	set(CMAKE_POSITION_INDEPENDENT_CODE TRUE)

	if (WITH_AKONADI)
		if (QT_MAJOR_VERSION EQUAL 6)
			find_package(KPim6Akonadi REQUIRED)
			find_package(KF6Contacts REQUIRED)
			set(AKONADI_LIBS KPim6::AkonadiCore KPim6::AkonadiWidgets KF6::Contacts)
		else ()
			find_package(KF5Akonadi REQUIRED)
			find_package(KF5Contacts REQUIRED)
			set(AKONADI_LIBS KF5::AkonadiCore KF5::AkonadiWidgets KF5::Contacts)
		endif ()
		message(STATUS "Akonadi OK")
		set(HAVE_AKONADI TRUE)
	endif (WITH_AKONADI)
else (WITH_QT)
	set(CMAKE_CXX_STANDARD 11)
endif (WITH_QT)

if (WITH_ALSA)
	find_package(ALSA)

	if (ALSA_FOUND)
		message(STATUS "libasound OK")
		set(HAVE_LIBASOUND TRUE)

		include_directories(${ALSA_INCLUDE_DIR})
	else (ALSA_FOUND)
		message(FATAL_ERROR "libasound not found!")
	endif (ALSA_FOUND)
endif (WITH_ALSA)

if (WITH_ZRTP)
	find_package(Zrtpcpp)
	
	if (ZRTPCPP_FOUND)
		message(STATUS "libzrtpcpp OK")
		set(HAVE_ZRTP TRUE)
		
		include_directories(${ZRTPCPP_INCLUDE_DIR})
	else (ZRTPCPP_FOUND)
		message(FATAL_ERROR "libzrtpcpp not found!")
	endif (ZRTPCPP_FOUND)
endif (WITH_ZRTP)

if (WITH_SPEEX)
	find_package(Speex)
	
	if (SPEEX_FOUND)
		message(STATUS "Speex OK")
		set(HAVE_SPEEX TRUE)
		
		include_directories(${SPEEX_INCLUDE_DIR})
	else (SPEEX_FOUND)
		message(FATAL_ERROR "Speex not found!")
	endif (SPEEX_FOUND)
endif (WITH_SPEEX)

if (WITH_ILBC)
	find_package(Ilbc)
	
	if (ILBC_FOUND)
		message(STATUS "iLBC OK")
		set(HAVE_ILBC TRUE)
		if (ILBC_CPP)
			set(HAVE_ILBC_CPP TRUE)
		endif (ILBC_CPP)
		
		include_directories(${ILBC_INCLUDE_DIR})
	else (ILBC_FOUND)
		message(FATAL_ERROR "iLBC not found!")
	endif (ILBC_FOUND)
endif (WITH_ILBC)

if (WITH_G729)
	find_package(G729)
	
	if (G729_FOUND)
		message(STATUS "bcg729 OK")
		set(HAVE_BCG729 TRUE)

		if (G729_ANNEX_B)
			set(HAVE_BCG729_ANNEX_B TRUE)
		endif (G729_ANNEX_B)
		
		include_directories(${G729_INCLUDE_DIR})
	else (G729_FOUND)
		message(FATAL_ERROR "bcg729 not found!")
	endif (G729_FOUND)
endif (WITH_G729)

if (WITH_GSM)
	find_package(Gsm)

	if (GSM_FOUND)
		message(STATUS "gsm OK")
		set(HAVE_GSM TRUE)

		include_directories(${GSM_INCLUDE_DIR})
	else (GSM_FOUND)
		message(FATAL_ERROR "gsm not found!")
	endif (GSM_FOUND)
endif (WITH_GSM)

if (WITH_AMR)
	find_package(Amr)

	if (AMR_FOUND)
		message(STATUS "AMR OK")
		set(HAVE_AMR TRUE)

		include_directories(${AMR_INCLUDE_DIRS})
	else (AMR_FOUND)
		message(FATAL_ERROR "AMR libraries not found! (need opencore-amr and vo-amrwbenc)")
	endif (AMR_FOUND)
endif (WITH_AMR)

check_include_file(unistd.h HAVE_UNISTD_H)
check_include_file(linux/types.h HAVE_LINUX_TYPES_H)
check_include_files("sys/socket.h;linux/errqueue.h" HAVE_LINUX_ERRQUEUE_H)

check_symbol_exists(strerror_r "string.h" HAVE_STRERROR_R)
if (HAVE_STRERROR_R)
	# Check whether the return type is (int) or (char *)
	# Code taken from Apache Thrift's ConfigureChecks.cmake
	check_cxx_source_compiles("
		#include <string.h>
		int main() {
			char b;
			char *a = strerror_r(0, &b, 0);
			return 0;
		}
	" STRERROR_R_CHAR_P)
endif (HAVE_STRERROR_R)

cmake_push_check_state()
list(APPEND CMAKE_REQUIRED_LIBRARIES ${RESOLV_LIBRARY})
check_cxx_source_compiles("
	#include <sys/types.h>
	#include <netinet/in.h>
	#include <arpa/nameser.h>
	#include <resolv.h>

	int main() { res_init(); return 0; }
" HAVE_RES_INIT)
cmake_pop_check_state()

test_big_endian(WORDS_BIGENDIAN)

set(datadir "${CMAKE_INSTALL_PREFIX}/share/twinkle")
configure_file(twinkle_config.h.in twinkle_config.h)
configure_file(twinkle.desktop.in twinkle.desktop)

include_directories("${CMAKE_BINARY_DIR}")

install(FILES
	${CMAKE_CURRENT_SOURCE_DIR}/data/providers.csv
	${CMAKE_CURRENT_SOURCE_DIR}/data/ringtone.wav
	${CMAKE_CURRENT_SOURCE_DIR}/data/ringback.wav
	${CMAKE_CURRENT_SOURCE_DIR}/src/gui/images/twinkle16.png
	${CMAKE_CURRENT_SOURCE_DIR}/src/gui/images/twinkle32.png
	${CMAKE_CURRENT_SOURCE_DIR}/src/gui/images/twinkle48.png
	DESTINATION share/twinkle)
install(FILES
	${CMAKE_CURRENT_SOURCE_DIR}/src/gui/images/twinkle48.png
	DESTINATION share/pixmaps
	RENAME twinkle.png)
install(FILES
	${CMAKE_CURRENT_BINARY_DIR}/twinkle.desktop
	DESTINATION share/applications)

install(FILES src/gui/images/twinkle16.png
	RENAME twinkle.png
	DESTINATION share/icons/hicolor/16x16/apps)
install(FILES src/gui/images/twinkle24.png
	RENAME twinkle.png
	DESTINATION share/icons/hicolor/24x24/apps)
install(FILES src/gui/images/twinkle32.png
	RENAME twinkle.png
	DESTINATION share/icons/hicolor/32x32/apps)
install(FILES src/gui/images/twinkle48.png
	RENAME twinkle.png
	DESTINATION share/icons/hicolor/48x48/apps)
install(FILES data/twinkle.svg
	DESTINATION share/icons/hicolor/scalable/apps)

install(FILES data/twinkle.1
	DESTINATION share/man/man1)

add_subdirectory(src)

