# OpenTitan sources used by cccd

These files come from [lowRISC OpenTitan at revision `e852312`](https://github.com/lowRISC/opentitan/tree/e852312af4e29bda9b84c673545400e5fd00e23b). They include the AES, HMAC, KMAC, entropy source, CSRNG, EDN and UART RTL, the UART DPI model and DIF, and register headers for the RV32 firmware. The Ibex RTL comes from the same OpenTitan revision, which imports Ibex at `7a4697f578c67c550fcad5e5e3078415e1f088d7`.

`hw/top/uart_regs.h` was generated with OpenTitan's `util/regtool.py -D`. `sw/device/lib/dif/autogen/dif_uart_autogen.{c,h}` were generated with `util/autogen_dif.py`. Both generators used `hw/ip/uart/data/uart.hjson` from the same revision. Paths in the generated comments are relative to the source trees.

`hw/top/aes_regs.h` was generated with `util/regtool.py -D` from `hw/ip/aes/data/aes.hjson` at the same revision.

`hw/top/hmac_regs.h` was generated with `util/regtool.py -D` from `hw/ip/hmac/data/hmac.hjson` at the same revision.

`hw/top/{kmac,entropy_src,csrng,edn}_regs.h` were generated with `util/regtool.py -D` from the corresponding `hw/ip/<ip>/data/<ip>.hjson` files at the same revision. The IP and primitive Verilator configuration files retain their upstream contents.

The flash controller and its register/PHY packages come from `hw/top_englishbreakfast/ip_autogen/flash_ctrl` at the same revision. The VP uses the upstream generic flash macro and bank model. The generated `hw/top/flash_ctrl_regs.h` comes from that controller's `data/flash_ctrl.hjson` using `util/regtool.py -D`.

See [LICENSE](LICENSE) and [NOTICE](NOTICE) for the upstream license and attribution.

OTBN RTL and its Verilator waivers come from `hw/ip/otbn` at the same revision.
`hw/top/otbn_regs.h` was generated with `util/regtool.py -D` from
`hw/ip/otbn/data/otbn.hjson`. The UART demo uses the assembled upstream
`p256_ecdsa_verify_test.s` vector, with its input and output offsets documented
in `sw/example/otbn/p256_vector.h`.
