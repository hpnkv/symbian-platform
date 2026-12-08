include_guard(GLOBAL)

# Build the helpers with the consuming executable's selected runtime ABI.
function(symbian_enable_guest_services target)
  target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")
  target_sources(${target} PRIVATE
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/guest_thread.cc"
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/guest_process.cc")
  target_link_libraries(${target} PRIVATE Symbian::Streams)
endfunction()

# Use a larger default stack for std::thread and other Open C callers that
# pass null pthread attributes. Native callers with explicit attributes keep
# their own stack policy.
function(symbian_set_default_thread_stack_sizes target)
  if(NOT ARGN)
    message(FATAL_ERROR "${target}: specify one or more default thread stack sizes")
  endif()
  foreach(bytes IN LISTS ARGN)
    if(NOT bytes MATCHES "^[1-9][0-9]*$" OR bytes LESS 8192 OR bytes GREATER 2147483647)
      message(FATAL_ERROR "${target}: invalid default thread stack size: ${bytes}")
    endif()
  endforeach()
  list(JOIN ARGN "," stack_sizes)
  set(source "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/guest_std_thread.cc")
  target_sources(${target} PRIVATE "${source}")
  set_property(SOURCE "${source}" TARGET_DIRECTORY ${target}
    PROPERTY COMPILE_DEFINITIONS
      "SYMBIAN_STD_THREAD_STACK_BYTES=$<TARGET_PROPERTY:SYMBIAN_STD_THREAD_STACK_BYTES>")
  set_property(TARGET ${target} PROPERTY SYMBIAN_STD_THREAD_STACK_BYTES "${stack_sizes}")
  target_link_libraries(${target} PRIVATE Symbian::Streams)
  target_link_options(${target} PRIVATE --wrap=pthread_create)
endfunction()

function(symbian_enable_pcm16 target)
  target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")
  set(source "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/guest_pcm16.cc")
  target_sources(${target} PRIVATE "${source}")
  symbian_enable_native_leaves(${target} SOURCES "${source}")
  target_link_libraries(${target} PRIVATE Symbian::DevSound)
endfunction()

function(symbian_enable_volume_keys target)
  target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")
  set(source "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/guest_volume_keys.cc")
  target_sources(${target} PRIVATE "${source}")
  symbian_enable_native_leaves(${target} SOURCES "${source}")
  target_link_libraries(${target} PRIVATE Symbian::RemConCore Symbian::ECom)
endfunction()
