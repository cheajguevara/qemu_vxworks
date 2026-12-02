# VxWorks 7 on QEMU (x86-64 / IA) — Raj Kamal Experiments

Experiments running Wind River **VxWorks 7** on **QEMU (`itl_generic_3_1_0_0`)** under **WSL (Ubuntu 24.04)**, including clean adaptations of examples from Raj Kamal's *Embedded Systems (2nd Ed.)* and interactive **Python ↔ QEMU** simulators.

## Prerequisite: Download the VxWorks SDK

The VxWorks SDK is **not** included in this repository due to its size (~2 GB archive / ~5 GB extracted). Before running any of the experiments:

1. Download **VxWorks SDK for IA - QEMU (x86-64)** from the Wind River Forums:
   https://forums.windriver.com/t/vxworks-software-development-kit-sdk/43
2. Extract it into this directory (`qemu_vxworks/`):
   ```bash
   sudo ln -sf bash /bin/sh
   tar -xjf wrsdk-vxworks7-qemu-*.tar.bz2 -C /mnt/f/ARM_EXP/qemu_vxworks
   ```

## Contents

- [rajkamal_source/](rajkamal_source/) — Adapted VxWorks 7 C examples (Ch. 9, 11, 12 + ACVM vending machine) and `sim_host.py` Python host simulator. See [rajkamal_source/README.md](rajkamal_source/README.md) for full build and run instructions.
- `Embedded Systems -Raj Kamal ( PDFDrive.com ).pdf` — Reference textbook.
