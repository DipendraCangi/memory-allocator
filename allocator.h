#ifndef ALLOCATOR_H
#define ALLOCATOR_H

#include <stddef.h>
#include <stdint.h>

/* ── Public API ─────────────────────────────────────────────────────────── */

void  *mem_malloc (size_t size);
void   mem_free   (void  *ptr);
void  *mem_calloc (size_t nmemb, size_t size);
void  *mem_realloc(void  *ptr,   size_t size);

/* ── Internal block layout ──────────────────────────────────────────────── */
/*
 *  Each block on the heap:
 *
 *   [ block_header ][ ── user data ── ][ block_footer ]
 *
 *  Header and footer both store (size | in_use_flag).
 *  The LSB of 'size' is the in-use bit (blocks are always 16-byte aligned,
 *  so the real size always has the lower 4 bits clear).
 *
 *  mmap-backed blocks set in_use = MMAP_FLAG (2) so free() can munmap them.
 */

#define ALIGNMENT       16
#define ALIGN(sz)       (((sz) + (ALIGNMENT-1)) & ~((size_t)(ALIGNMENT-1)))

#define IN_USE          1
#define MMAP_FLAG       2
#define MMAP_THRESHOLD  (128 * 1024)   /* 128 KB */

/* Canary for debug mode */
#define CANARY_VALUE    0xDEADBEEFU
#define FREE_MAGIC      0xFEEEFEEEU

typedef struct {
    size_t   size;       /* user-data size (aligned), NOT including header/footer */
    int      in_use;     /* IN_USE | MMAP_FLAG | 0 */
#ifdef MEM_DEBUG
    uint32_t free_magic; /* set to FREE_MAGIC on free; checked on reuse */
#endif
} block_header_t;

typedef struct {
    size_t size;         /* mirror of header->size — enables backward traversal */
    int    in_use;
} block_footer_t;

/* Pointer arithmetic helpers */
#define HDR(ptr)        ((block_header_t *)(ptr) - 1)
#define FOOTER(hdr)     ((block_footer_t *)((char *)((hdr)+1) + (hdr)->size))
#define NEXT_HDR(hdr)   ((block_header_t *)((char *)FOOTER(hdr) + sizeof(block_footer_t)))
#define PREV_FOOTER(hdr)((block_footer_t *)((char *)(hdr) - sizeof(block_footer_t)))
#define PREV_HDR(hdr)   ((block_header_t *)((char *)(hdr) \
                         - sizeof(block_header_t) \
                         - PREV_FOOTER(hdr)->size \
                         - sizeof(block_footer_t)))

/* Overhead = header + footer */
#define BLOCK_OVERHEAD  (sizeof(block_header_t) + sizeof(block_footer_t))
#define MIN_BLOCK_SIZE  ALIGNMENT   /* minimum user-data size after split */

/* ── Debug helpers ──────────────────────────────────────────────────────── */

#ifdef MEM_DEBUG
  #include <stdio.h>
  #include <stdlib.h>
  #define ALLOC_ABORT(fmt, ...) \
      do { fprintf(stderr, "[mem_debug] " fmt "\n", ##__VA_ARGS__); abort(); } while (0)
  void mem_debug_dump(void);   /* print all blocks */
#else
  #define ALLOC_ABORT(fmt, ...) do {} while (0)
  #define mem_debug_dump()      do {} while (0)
#endif

#endif /* ALLOCATOR_H */
