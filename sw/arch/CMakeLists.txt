add_library(cccd_arch STATIC
  startup/startup_cccd.S
  startup/system_cccd.c
)

target_include_directories(cccd_arch PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

target_compile_options(cccd_arch PUBLIC
  $<$<COMPILE_LANGUAGE:ASM>:--target=riscv32-unknown-elf>
  -march=rv32imc_zicsr_zifencei
  -mabi=ilp32
  -Os
  -ffreestanding
  -ffunction-sections
  -fdata-sections
)
