# Cross toolchain for the Raspberry Pi 1 (ARMv6 hard float): Bootlin's GCC 15.3 compiling against the Pi's own glibc
# 2.41 headers/libraries (unpacked from the Raspbian .debs in this directory's root/). The libstdc++ and libgcc runtime
# are linked statically (the Pi has GCC 14's, the headers here are 15.3's). See project notes docs/RASPBERRY-PI-1-PORT.md.
set(PI_SYSROOT /home/user/dl/pi-sysroot/root)
set(PI_ARCH_INC "${PI_SYSROOT}/usr/include/arm-linux-gnueabihf")
set(PI_ARCH_LIB "${PI_SYSROOT}/usr/lib/arm-linux-gnueabihf")
set(CMAKE_SYSROOT "${PI_SYSROOT}")
set(CMAKE_FIND_ROOT_PATH "${PI_SYSROOT}")
set(CMAKE_C_FLAGS "-O2 -g0 -isystem ${PI_ARCH_INC} -B${PI_ARCH_LIB}" CACHE STRING "")
set(CMAKE_CXX_FLAGS "-O2 -g0 -isystem ${PI_ARCH_INC} -B${PI_ARCH_LIB}" CACHE STRING "")
set(CMAKE_EXE_LINKER_FLAGS "-L${PI_ARCH_LIB} -Wl,-rpath-link,${PI_ARCH_LIB} -static-libstdc++ -static-libgcc" CACHE STRING "")
set(CMAKE_SHARED_LINKER_FLAGS "-L${PI_ARCH_LIB} -Wl,-rpath-link,${PI_ARCH_LIB}" CACHE STRING "")
include(/home/user/dl/bootlin-armv6-2026.08/x/share/buildroot/toolchainfile.cmake)
set(ENV{PKG_CONFIG_SYSROOT_DIR} "${PI_SYSROOT}")
set(ENV{PKG_CONFIG_LIBDIR} "${PI_ARCH_LIB}/pkgconfig:${PI_SYSROOT}/usr/share/pkgconfig")
