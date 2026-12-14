
# xv6 Kernel Extensions

An extension of the xv6 RISC-V operating system developed as part of the **CS-303: Operating Systems** course, inspired by MIT 6.1810.

The project extends the xv6 kernel with additional functionality in process management, file systems, and virtual memory management.

## Features

### 1. Periodic User-Level Alarms

Introduces two system calls:

- `sigalarm(interval, handler)`
- `sigreturn()`

A process can register a user-defined function that executes periodically based on the CPU time consumed by the process.

When the specified number of timer ticks has elapsed, the kernel saves the current execution context and transfers control to the registered handler. Once the handler finishes, `sigreturn()` restores the original register values and resumes the interrupted program.

The implementation prevents nested alarm executions and allows alarms to be disabled by setting the interval to zero.

### 2. File-System Enhancements

#### Large File Support

The original xv6 file system supports files containing a maximum of 268 data blocks. This limitation is extended by introducing doubly indirect block addressing while preserving the original on-disk inode size.

| Block Addressing | Original xv6 | Modified xv6 |
|---|---:|---:|
| Direct blocks | 12 | 11 |
| Singly indirect data blocks | 256 | 256 |
| Doubly indirect data blocks | 0 | 65,536 |
| Maximum data blocks | 268 | 65,803 |
| Maximum file size | 268 KiB | 64.26 MiB |

The implementation updates block allocation, block lookup, and file truncation to correctly manage all three levels of addressing.

#### Symbolic Links

Introduces the `symlink(target, path)` system call, allowing files and directories to be referenced through another pathname.

The implementation supports:

- Creation and resolution of symbolic links.
- Absolute and relative target paths.
- Chained symbolic links.
- Detection of cyclic links.
- Creation of links to nonexistent targets.
- Opening the symbolic link itself using `O_NOFOLLOW`.

Unlike hard links, symbolic links reference a pathname rather than a specific inode.

### 3. Memory-Mapped Files

Introduces two system calls:

- `mmap()`
- `munmap()`

Memory mapping allows a process to access file contents directly through its virtual address space instead of explicitly using `read()` and `write()`.

The implementation includes:

- **Virtual Memory Areas (VMAs):** Maintain information about each mapped region.
- **Lazy allocation:** Physical pages are allocated only when accessed.
- **Page fault handling:** Loads the required file contents into memory on demand.
- **Memory protection:** Supports read and write permissions.
- **MAP_SHARED:** Modified pages are written back to the underlying file.
- **MAP_PRIVATE:** Modifications remain private and are discarded when unmapped.
- **Partial unmapping:** Supports removing mappings from the beginning or end of a region.
- **Process lifecycle management:** Preserves mappings across `fork()` and releases resources during process exit.

The implementation follows xv6 teaching-lab semantics rather than providing a complete POSIX memory-mapping subsystem.

## System Calls Added

| System Call | Description |
|---|---|
| `sigalarm()` | Registers a periodic alarm handler |
| `sigreturn()` | Restores the interrupted execution context |
| `symlink()` | Creates a symbolic link |
| `mmap()` | Maps a file into virtual memory |
| `munmap()` | Removes an existing memory mapping |

## Build and Run

### Prerequisites

- RISC-V GNU toolchain
- QEMU RISC-V system emulator
- GNU Make
- GCC

### Clone the Repository

```bash
git clone https://github.com/Klaze3083/xv6-Kernel-Extensions.git
cd xv6-Kernel-Extensions
```

### Build and Launch

```bash
make clean
make qemu
```

To exit QEMU, press `Ctrl+A` followed by `X`.

## Testing

The repository includes user-level test programs for the implemented features.

Run the following commands inside the xv6 shell:

```bash
alarmtest
bigfile
symlinktest
mmaptest
```

## References

- [MIT xv6 RISC-V](https://github.com/mit-pdos/xv6-riscv)
- [MIT 6.1810 — Operating System Engineering](https://pdos.csail.mit.edu/6.1810/)

## License

This project builds upon the original MIT xv6 operating system. The original license and copyright notices are retained in the repository.
