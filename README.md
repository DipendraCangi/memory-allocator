# memory-allocator

A custom `malloc/free` implementation in C, built from scratch to understand how dynamic memory allocation works at the systems level.

Implements the same core ideas used in **glibc's ptmalloc** and the **Linux kernel's slab allocator** — relevant for kernel development and systems programming.

---

## Features

| Phase | Feature |
|-------|---------|
| 1 | `sbrk`-based heap expansion with block headers |
| 2 | First-fit free list — `malloc` and `free` |
| 3 | Boundary-tag coalescing to reduce fragmentation |
| 4 | `mmap` for large allocations (≥ 128 KB) |
| 5 | `realloc`, `calloc`, 16-byte alignment |
| 6 | Debug mode — canary-based overflow and double-free detection |

---

## Build

```bash
make          # build shared library + test binaries
make test     # run all tests
make clean    # clean build artifacts
```

Requires: GCC, Linux (uses `sbrk`, `mmap`)

---

## Usage

```c
#include "allocator.h"

void *ptr = mem_malloc(64);
mem_free(ptr);

void *arr = mem_calloc(10, sizeof(int));
arr = mem_realloc(arr, 20 * sizeof(int));
mem_free(arr);
```

To replace system `malloc` globally (LD_PRELOAD trick):

```bash
make lib
LD_PRELOAD=./build/liballoc.so ./your_program
```

---

## Architecture

```
Heap (grows →)
┌──────────┬──────────────┬──────────┬──────────────┬────────
│  Header  │  User Data   │  Footer  │  Header      │  ...
│ (size|1) │  (N bytes)   │ (size|1) │ (size|0)     │
└──────────┴──────────────┴──────────┴──────────────┴────────
           ↑                          ↑
      ptr returned               free block
      to user
```

- **Header + Footer (boundary tags)**: enables O(1) coalescing in both directions
- **Size field LSB**: used as `in_use` flag (since blocks are aligned, LSB is always 0 otherwise)
- **Free list**: implicit linked list (explicit free list planned in a future phase)

---

## References

- *Computer Systems: A Programmer's Perspective* (CS:APP) — Chapter 9
- GNU libc malloc internals
- `man 2 sbrk`, `man 2 mmap`
