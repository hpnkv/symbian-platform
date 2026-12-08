cmake_minimum_required(VERSION 3.28)
project(cpp_exception_probe LANGUAGES CXX ASM)
include(SymbianApp)
include(SymbianNativeSurface)

symbian_add_executable(cpp_exception_probe main.cc throw.cc)
symbian_enable_cpp_exceptions(cpp_exception_probe SOURCES main.cc throw.cc)
symbian_publish_executable(cpp_exception_probe UID3 0xe00050b0)
