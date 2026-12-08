cmake_minimum_required(VERSION 3.28)
project(filesystem_probe LANGUAGES CXX ASM)
include(SymbianApp)

symbian_add_executable(filesystem_probe probe.cc)
target_link_libraries(filesystem_probe PRIVATE Symbian::Streams)
symbian_publish_executable(filesystem_probe UID3 0xe00050b2)
