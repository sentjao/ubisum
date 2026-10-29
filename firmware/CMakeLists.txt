# The firmware of the device: an ESP-IDF project. The components are found in
# components/ (core, platform); main/ is the composition root.
cmake_minimum_required(VERSION 3.22)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(ubisum)
