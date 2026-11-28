# easy-microkernel

An experimental x86-64 microkernel written in freestanding C and x86-64 assembly. The project is being developed as a learning and systems-programming project, with Limine used to load the kernel and the initial user-space module.

> **Status:** Early development. This is not a complete operating system and is not intended for production use.

## Current features

- **Limine boot:** Requests the Limine memory map, higher-half direct map (HHDM), and the initial user-space module.
- **Physical memory management:** Bitmap-based page allocator using usable memory regions reported by Limine.
- **Virtual memory management:** Four-level x86-64 paging, with a separate page-table root and user mappings for each created user thread. The kernel's upper-half mappings are copied into new address spaces.
- **CPU setup:** GDT, TSS, and an IDT containing the first 32 CPU exception vectors.
- **System calls:** A small x86-64 `SYSCALL`/`SYSRET` interface.
- **Scheduling:** Cooperative round-robin scheduling with a fixed-size thread table.
- **IPC:** Synchronous rendezvous-style message passing through endpoints. Each message carries three 64-bit words.
- **Serial output:** COM1-based kernel and user-space debug output.
- **Bootable image:** The Makefile creates an ISO that includes Limine BIOS and UEFI boot files.

## Demonstration

The kernel loads `init.bin` as a Limine module and starts two user threads from the same binary:

- **Thread 1** acts as a server. It receives messages on endpoint `0` and sends the received first word multiplied by two to endpoint `1`.
- **Thread 2** acts as a client. It sends the values `1`, `2`, and `3`, receives the replies, and exits.

The expected client replies are `2`, `4`, and `6`. Kernel and user-space messages are written to the serial console.

## Requirements

The build uses the following tools:

- GNU Make
- GCC with x86-64 code-generation support
- GNU Binutils (`ld` and `objcopy`)
- Git, curl, and tar (used by the dependency download target)
- `xorriso` (to create the bootable ISO)
- `qemu-system-x86_64` (to run the image)
- OVMF firmware (optional; required for the UEFI QEMU target)

The build is intended for a Linux development environment. A cross-compiler is not currently configured; the Makefile uses the host `gcc` and `ld` commands.

## Build

Clone the repository:

```sh
git clone https://github.com/Brine28/easy-microkernel.git
cd easy-microkernel
```

Build the ISO:

```sh
make
```

The Makefile downloads the external Limine dependencies when their directories are missing:

- [`limine-protocol`](https://github.com/limine-bootloader/limine-protocol)
- The `limine-binary` archive from the latest Limine release

It then builds the Limine utility and compiles the kernel and user-space image.

## Run with QEMU

### BIOS

```sh
make run
```

This starts QEMU with the ISO as a boot CD and sends the serial console to the terminal. The command uses a QEMU `q35` machine with 256 MiB of RAM.

### UEFI

```sh
make run-uefi
```

The default OVMF firmware path in the Makefile is `/usr/share/OVMF/OVMF_CODE.fd`. Override it when your distribution stores the firmware elsewhere:

```sh
make run-uefi OVMF=/path/to/OVMF_CODE.fd
```

## Useful Make targets

| Command | Description |
| --- | --- |
| `make` | Build the kernel, user-space binary, and bootable ISO. |
| `make deps` | Download the Limine dependencies if they are missing. |
| `make run` | Build and boot the ISO in QEMU using BIOS. |
| `make run-uefi` | Build and boot the ISO in QEMU using OVMF/UEFI. |
| `make clean` | Remove generated build files and the ISO. |

## Source layout

```text
easy-microkernel/
├── include/
│   └── abi.h          # Kernel/user-space syscall ABI
├── kernel/
│   ├── cpu.c          # GDT, TSS, IDT, exceptions, syscall setup
│   ├── entry.S        # Exception stubs, syscall entry, context switching
│   ├── kernel.h       # Kernel interfaces and shared declarations
│   ├── lib.c          # Serial output, minimal printf, memory routines
│   ├── main.c         # Kernel entry point and initial thread creation
│   ├── mm.c           # Physical and virtual memory management
│   ├── sched.c        # Threads, scheduler, IPC, syscall dispatch
│   └── linker.ld      # Kernel linker script
├── user/
│   ├── init.c         # Example user-space IPC server/client
│   └── user.ld        # User-space linker script
├── limine.conf        # Limine boot configuration
├── Makefile
└── .gitignore
```

## Current limitations

This project is intentionally small and still under active development. The current implementation has important limitations:

- Scheduling is cooperative; there is no timer-driven preemption yet.
- The legacy PIC is masked, and a general hardware interrupt or device-driver framework is not implemented.
- Thread and IPC endpoint tables have fixed capacities (16 entries each, including the idle thread in the thread table).
- Thread-exit memory reclamation is not implemented yet.
- There is no filesystem, storage stack, network stack, general-purpose program loader, or SMP support.
- The user-space ABI and memory-management implementation are minimal and should not be treated as a security boundary.

## License

No project-level license has been added yet. Until a license is added, the repository should not be assumed to grant standard open-source reuse, modification, or redistribution permissions. The Limine dependencies retain their own licenses.
