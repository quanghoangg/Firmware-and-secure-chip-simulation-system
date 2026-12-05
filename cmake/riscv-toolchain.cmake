set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR riscv32)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES RISCV_TOOLCHAIN_ROOT)

if(RISCV_TOOLCHAIN_ROOT)
  set(_llvm_hint "${RISCV_TOOLCHAIN_ROOT}/bin")
endif()
find_program(CCCD_RISCV_CLANG NAMES riscv32-unknown-elf-clang clang
  NAMES_PER_DIR HINTS ${_llvm_hint} REQUIRED)
get_filename_component(_riscv_bin "${CCCD_RISCV_CLANG}" DIRECTORY)
find_program(CCCD_RISCV_LLD NAMES ld.lld riscv32-unknown-elf-ld.lld
  NAMES_PER_DIR HINTS "${_riscv_bin}" REQUIRED)
find_program(CCCD_RISCV_OBJCOPY NAMES llvm-objcopy riscv32-unknown-elf-objcopy
  NAMES_PER_DIR HINTS "${_riscv_bin}")
if(CCCD_RISCV_OBJCOPY)
  set(CCCD_OBJCOPY_COMMAND "${CCCD_RISCV_OBJCOPY}")
else()
  find_program(CCCD_HOST_OBJCOPY NAMES objcopy REQUIRED)
  # Host GNU objcopy can read the ELF even without a RISC-V BFD target.
  set(CCCD_OBJCOPY_COMMAND "${CCCD_HOST_OBJCOPY}" -I elf32-little)
endif()

set(CMAKE_C_COMPILER "${CCCD_RISCV_CLANG}")
set(CMAKE_ASM_COMPILER "${CMAKE_C_COMPILER}")
set(CMAKE_C_COMPILER_TARGET riscv32-unknown-elf)
set(CMAKE_ASM_COMPILER_TARGET riscv32-unknown-elf)
