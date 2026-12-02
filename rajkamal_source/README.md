# Raj Kamal *Embedded Systems* — VxWorks 7 QEMU Examples & Python Simulators

This folder contains clean, runnable adaptations of the VxWorks examples from Raj Kamal's *Embedded Systems (2nd Edition)* for **VxWorks 7 SDK (`wrsdk-vxworks7-qemu-1.18.0`)** running on **QEMU (`itl_generic_3_1_0_0`)** in WSL.

> **Prerequisite:** The VxWorks SDK is not included in this repo. Download **VxWorks SDK for IA - QEMU (x86-64)** from https://forums.windriver.com/t/vxworks-software-development-kit-sdk/43 and extract it into `qemu_vxworks/` before trying any of these experiments.

## Files

| File | Book Reference | Type | Description |
| :--- | :--- | :--- | :--- |
| `ex9_21_to_9_25_rtos_basics.c` | Ch. 9, Ex. 9.21–9.25 | RTP (`.vxe`) | `taskSpawn`, binary/mutex/counting semaphores, and message queues |
| `ex9_26_pipe_dkm.c` | Ch. 9, Ex. 9.26 | DKM (`.out`) | Kernel-space named pipes (`pipeDrv`, `pipeDevCreate`, `select`) |
| `ex11_2_tcpip_pipeline.c` | Ch. 11, Ex. 11.2 | RTP (`.vxe`) | 6-task TCP/UDP/IP/NetDrv byte-stream pipeline with semaphores & queues |
| `ex12_1_acc_cruise_control.c` | Ch. 12, Ex. 12.1 | RTP (`.vxe`) | 5-task Adaptive Cruise Control (ACC) with optional Python TCP bridge |
| `acvm_vending_vxworks.c` | Ch. 1 & 11 (ACVM) | RTP (`.vxe`) | Coffee/Chocolate Vending Machine modeled in VxWorks tasks + IPCs |
| `sim_host.py` | Host Simulator | Python 3 | Interactive TCP server (`0.0.0.0:5555`) for ACVM & ACC inside QEMU |

---

## How Python + QEMU Communicate

When you boot QEMU with user-mode networking (from the SDK `README.md`):

```bash
qemu-system-x86_64 -m 1024M -kernel vxsdk/bsps/itl_generic_3_1_0_0/vxWorks \
  -net nic -net user,hostfwd=tcp::1534-:1534,hostfwd=tcp::2345-:2345 \
  -display none -serial stdio -monitor none \
  -append "bootline:fs(0,0)host:vxWorks h=10.0.2.2 e=10.0.2.15 u=target pw=vxTarget o=gei0"
```

- The **VxWorks guest** has IP `10.0.2.15`.
- The **WSL host** is reachable from inside VxWorks at **`10.0.2.2`**!
- By running `python3 sim_host.py` on WSL (listening on port `5555`), any VxWorks RTP inside QEMU can connect directly to `10.0.2.2:5555` over TCP without any extra QEMU `hostfwd` flags.

---

## Building the RTP Examples (`.vxe`) in WSL

1. Ensure `/bin/sh` points to `bash` (Ubuntu defaults to `dash`, which causes `sdkenv.sh` to exit early):
   ```bash
   sudo ln -sf bash /bin/sh
   ```

2. Source the SDK environment:
   ```bash
   cd /mnt/f/ARM_EXP/qemu_vxworks/wrsdk-vxworks7-qemu-1.18.0
   source sdkenv.sh
   ```

3. Compile any RTP example into `~/vx_apps` (or your FTP root):
   ```bash
   mkdir -p ~/vx_apps
   cd /mnt/f/ARM_EXP/qemu_vxworks/rajkamal_source

   wr-cc -rtp ex9_21_to_9_25_rtos_basics.c -static -o ~/vx_apps/ex9_basics.vxe
   wr-cc -rtp ex11_2_tcpip_pipeline.c      -static -o ~/vx_apps/ex11_tcpip.vxe
   wr-cc -rtp ex12_1_acc_cruise_control.c  -static -o ~/vx_apps/ex12_acc.vxe
   wr-cc -rtp acvm_vending_vxworks.c       -static -o ~/vx_apps/acvm.vxe
   ```

4. Start the FTP server in WSL (so VxWorks can access `~/vx_apps` as `host:vx_apps`):
   ```bash
   sudo python3 -m pyftpdlib -p 21 -u target -P vxTarget -i 127.0.0.1 -d $HOME &
   ```

5. For **interactive Python + QEMU** (`acvm.vxe` or `ex12_acc.vxe`), start the Python host simulator in another WSL terminal:
   ```bash
   python3 /mnt/f/ARM_EXP/qemu_vxworks/rajkamal_source/sim_host.py
   ```

6. Boot VxWorks on QEMU in WSL:

   - **Recommended** (allows exiting QEMU with `Ctrl+A` then `x`):
     ```bash
     cd /mnt/f/ARM_EXP/qemu_vxworks/wrsdk-vxworks7-qemu-1.18.0
     qemu-system-x86_64 -m 1024M -kernel vxsdk/bsps/itl_generic_3_1_0_0/vxWorks \
       -net nic -net user,hostfwd=tcp::1534-:1534,hostfwd=tcp::2345-:2345 \
       -nographic \
       -append "bootline:fs(0,0)host:vxWorks h=10.0.2.2 e=10.0.2.15 u=target pw=vxTarget o=gei0"
     ```
   - **Alternative** (SDK default `-serial stdio -monitor none`; note that `Ctrl+A` is forwarded to VxWorks, so exit from another WSL terminal with `pkill -f qemu-system-x86_64`):
     ```bash
     cd /mnt/f/ARM_EXP/qemu_vxworks/wrsdk-vxworks7-qemu-1.18.0
     qemu-system-x86_64 -m 1024M -kernel vxsdk/bsps/itl_generic_3_1_0_0/vxWorks \
       -net nic -net user,hostfwd=tcp::1534-:1534,hostfwd=tcp::2345-:2345 \
       -display none -serial stdio -monitor none \
       -append "bootline:fs(0,0)host:vxWorks h=10.0.2.2 e=10.0.2.15 u=target pw=vxTarget o=gei0"
     ```

7. Inside the VxWorks QEMU shell, switch to `cmd` and run:
   ```text
   -> cmd
   [vxWorks *]# cd host:vx_apps
   [vxWorks *]# ls
   [vxWorks *]# acvm.vxe 10.0.2.2
   ```
   *(Or run `ex12_acc.vxe 10.0.2.2`, `ex9_basics.vxe`, or `ex11_tcpip.vxe`.)*
