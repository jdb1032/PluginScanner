# Install script for directory: D:/Program Files/Plugin Dev/PluginScanner/build-vendor-feat/_deps/juce-src

# Set the install prefix
if(NOT DEFINED CMAKE_INSTALL_PREFIX)
  set(CMAKE_INSTALL_PREFIX "C:/Program Files/PluginScanner")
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

# Is this installation the result of a crosscompile?
if(NOT DEFINED CMAKE_CROSSCOMPILING)
  set(CMAKE_CROSSCOMPILING "FALSE")
endif()

if(NOT CMAKE_INSTALL_LOCAL_ONLY)
  # Include the install script for the subdirectory.
  include("D:/Program Files/Plugin Dev/PluginScanner/build-vendor-feat/_deps/juce-build/tools/modules/cmake_install.cmake")
endif()

if(NOT CMAKE_INSTALL_LOCAL_ONLY)
  # Include the install script for the subdirectory.
  include("D:/Program Files/Plugin Dev/PluginScanner/build-vendor-feat/_deps/juce-build/tools/extras/Build/cmake_install.cmake")
endif()

if(CMAKE_INSTALL_COMPONENT STREQUAL "Unspecified" OR NOT CMAKE_INSTALL_COMPONENT)
  file(INSTALL DESTINATION "${CMAKE_INSTALL_PREFIX}/lib/cmake/JUCE-7.0.12" TYPE FILE FILES
    "D:/Program Files/Plugin Dev/PluginScanner/build-vendor-feat/_deps/juce-build/tools/JUCEConfigVersion.cmake"
    "D:/Program Files/Plugin Dev/PluginScanner/build-vendor-feat/_deps/juce-build/tools/JUCEConfig.cmake"
    "D:/Program Files/Plugin Dev/PluginScanner/build-vendor-feat/_deps/juce-src/extras/Build/CMake/JUCECheckAtomic.cmake"
    "D:/Program Files/Plugin Dev/PluginScanner/build-vendor-feat/_deps/juce-src/extras/Build/CMake/JUCEHelperTargets.cmake"
    "D:/Program Files/Plugin Dev/PluginScanner/build-vendor-feat/_deps/juce-src/extras/Build/CMake/JUCEModuleSupport.cmake"
    "D:/Program Files/Plugin Dev/PluginScanner/build-vendor-feat/_deps/juce-src/extras/Build/CMake/JUCEUtils.cmake"
    "D:/Program Files/Plugin Dev/PluginScanner/build-vendor-feat/_deps/juce-src/extras/Build/CMake/JuceLV2Defines.h.in"
    "D:/Program Files/Plugin Dev/PluginScanner/build-vendor-feat/_deps/juce-src/extras/Build/CMake/LaunchScreen.storyboard"
    "D:/Program Files/Plugin Dev/PluginScanner/build-vendor-feat/_deps/juce-src/extras/Build/CMake/PIPAudioProcessor.cpp.in"
    "D:/Program Files/Plugin Dev/PluginScanner/build-vendor-feat/_deps/juce-src/extras/Build/CMake/PIPAudioProcessorWithARA.cpp.in"
    "D:/Program Files/Plugin Dev/PluginScanner/build-vendor-feat/_deps/juce-src/extras/Build/CMake/PIPComponent.cpp.in"
    "D:/Program Files/Plugin Dev/PluginScanner/build-vendor-feat/_deps/juce-src/extras/Build/CMake/PIPConsole.cpp.in"
    "D:/Program Files/Plugin Dev/PluginScanner/build-vendor-feat/_deps/juce-src/extras/Build/CMake/RecentFilesMenuTemplate.nib"
    "D:/Program Files/Plugin Dev/PluginScanner/build-vendor-feat/_deps/juce-src/extras/Build/CMake/UnityPluginGUIScript.cs.in"
    "D:/Program Files/Plugin Dev/PluginScanner/build-vendor-feat/_deps/juce-src/extras/Build/CMake/checkBundleSigning.cmake"
    "D:/Program Files/Plugin Dev/PluginScanner/build-vendor-feat/_deps/juce-src/extras/Build/CMake/copyDir.cmake"
    "D:/Program Files/Plugin Dev/PluginScanner/build-vendor-feat/_deps/juce-src/extras/Build/CMake/juce_runtime_arch_detection.cpp"
    "D:/Program Files/Plugin Dev/PluginScanner/build-vendor-feat/_deps/juce-src/extras/Build/CMake/juce_LinuxSubprocessHelper.cpp"
    )
endif()

if(CMAKE_INSTALL_COMPONENT)
  if(CMAKE_INSTALL_COMPONENT MATCHES "^[a-zA-Z0-9_.+-]+$")
    set(CMAKE_INSTALL_MANIFEST "install_manifest_${CMAKE_INSTALL_COMPONENT}.txt")
  else()
    string(MD5 CMAKE_INST_COMP_HASH "${CMAKE_INSTALL_COMPONENT}")
    set(CMAKE_INSTALL_MANIFEST "install_manifest_${CMAKE_INST_COMP_HASH}.txt")
    unset(CMAKE_INST_COMP_HASH)
  endif()
else()
  set(CMAKE_INSTALL_MANIFEST "install_manifest.txt")
endif()

if(NOT CMAKE_INSTALL_LOCAL_ONLY)
  string(REPLACE ";" "\n" CMAKE_INSTALL_MANIFEST_CONTENT
       "${CMAKE_INSTALL_MANIFEST_FILES}")
  file(WRITE "D:/Program Files/Plugin Dev/PluginScanner/build-vendor-feat/_deps/juce-build/tools/${CMAKE_INSTALL_MANIFEST}"
     "${CMAKE_INSTALL_MANIFEST_CONTENT}")
endif()
