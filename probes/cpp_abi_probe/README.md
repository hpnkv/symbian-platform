# Guest C++ ABI probe

Build with an Open C Streams SDK from this checkout. The probe exercises RTTI
cross-casts across a multiple-inheritance hierarchy and verifies isolation and
destruction of emulated thread-local objects on the EXE's initial thread and
in both an Open C pthread and a standard C++ worker. The executable must
exit normally with code zero.
