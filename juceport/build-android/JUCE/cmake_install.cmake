# Install script for directory: /home/admin/JUCE

# Set the install prefix
if(NOT DEFINED CMAKE_INSTALL_PREFIX)
  set(CMAKE_INSTALL_PREFIX "/usr/local")
endif()
string(REGEX REPLACE "/$" "" CMAKE_INSTALL_PREFIX "${CMAKE_INSTALL_PREFIX}")

# Set the install configuration name.
if(NOT DEFINED CMAKE_INSTALL_CONFIG_NAME)
  if(BUILD_TYPE)
    string(REGEX REPLACE "^[^A-Za-z0-9_]+" ""
           CMAKE_INSTALL_CONFIG_NAME "${BUILD_TYPE}")
  else()
    set(CMAKE_INSTALL_CONFIG_NAME "Release")
  endif()
  message(STATUS "Install configuration: \"${CMAKE_INSTALL_CONFIG_NAME}\"")
endif()

# Set the component getting installed.
if(NOT CMAKE_INSTALL_COMPONENT)
  if(COMPONENT)
    message(STATUS "Install component: \"${COMPONENT}\"")
    set(CMAKE_INSTALL_COMPONENT "${COMPONENT}")
  else()
    set(CMAKE_INSTALL_COMPONENT)
  endif()
endif()

# Install shared libraries without execute permission?
if(NOT DEFINED CMAKE_INSTALL_SO_NO_EXE)
  set(CMAKE_INSTALL_SO_NO_EXE "1")
endif()

# Is this installation the result of a crosscompile?
if(NOT DEFINED CMAKE_CROSSCOMPILING)
  set(CMAKE_CROSSCOMPILING "TRUE")
endif()

# Set default install directory permissions.
if(NOT DEFINED CMAKE_OBJDUMP)
  set(CMAKE_OBJDUMP "/home/admin/Android/Sdk/ndk/27.2.12479018/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-objdump")
endif()

if(NOT CMAKE_INSTALL_LOCAL_ONLY)
  # Include the install script for the subdirectory.
  include("/home/admin/projects/bristol-0.60.11/juceport/build-android/JUCE/modules/cmake_install.cmake")
endif()

if(NOT CMAKE_INSTALL_LOCAL_ONLY)
  # Include the install script for the subdirectory.
  include("/home/admin/projects/bristol-0.60.11/juceport/build-android/JUCE/extras/Build/cmake_install.cmake")
endif()

if("x${CMAKE_INSTALL_COMPONENT}x" STREQUAL "xUnspecifiedx" OR NOT CMAKE_INSTALL_COMPONENT)
  file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/lib/cmake/JUCE-8.0.13" TYPE FILE FILES
    "/home/admin/projects/bristol-0.60.11/juceport/build-android/JUCE/JUCEConfigVersion.cmake"
    "/home/admin/projects/bristol-0.60.11/juceport/build-android/JUCE/JUCEConfig.cmake"
    "/home/admin/JUCE/extras/Build/CMake/JUCECheckAtomic.cmake"
    "/home/admin/JUCE/extras/Build/CMake/JUCEHelperTargets.cmake"
    "/home/admin/JUCE/extras/Build/CMake/JUCEModuleSupport.cmake"
    "/home/admin/JUCE/extras/Build/CMake/JUCEUtils.cmake"
    "/home/admin/JUCE/extras/Build/CMake/JuceLV2Defines.h.in"
    "/home/admin/JUCE/extras/Build/CMake/LaunchScreen.storyboard"
    "/home/admin/JUCE/extras/Build/CMake/PIPAudioProcessor.cpp.in"
    "/home/admin/JUCE/extras/Build/CMake/PIPAudioProcessorWithARA.cpp.in"
    "/home/admin/JUCE/extras/Build/CMake/PIPComponent.cpp.in"
    "/home/admin/JUCE/extras/Build/CMake/PIPConsole.cpp.in"
    "/home/admin/JUCE/extras/Build/CMake/RecentFilesMenuTemplate.nib"
    "/home/admin/JUCE/extras/Build/CMake/UnityPluginGUIScript.cs.in"
    "/home/admin/JUCE/extras/Build/CMake/checkBundleSigning.cmake"
    "/home/admin/JUCE/extras/Build/CMake/copyDir.cmake"
    "/home/admin/JUCE/extras/Build/CMake/juce_runtime_arch_detection.cpp"
    "/home/admin/JUCE/extras/Build/CMake/juce_LinuxSubprocessHelper.cpp"
    )
endif()

if("x${CMAKE_INSTALL_COMPONENT}x" STREQUAL "xUnspecifiedx" OR NOT CMAKE_INSTALL_COMPONENT)
  file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/lib/cmake/JUCE-8.0.13" TYPE DIRECTORY FILES "/home/admin/JUCE/extras/Build/CMake/juce_vst3_helper")
endif()

