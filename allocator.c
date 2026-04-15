/*
 * allocator.c — core malloc/free implementation
 *
 */
#include "allocator.h"

#include <unistd.h>     /* sbrk */
#include <sys/mman.h>   /* mmap, munmap */
#include <string.h>     /* memset, memcpy */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

/* ── Heap state ─────────────────────────────────────────────────────────── */

static void *heap_start = NULL;   /* first block header on the heap */

/* ── Internal helpers ───────────────────────────────────────────────────── */

/* Write both header and footer for a block */
static void set_block(block_header_t *hdr, size_t size, int in_use)
{
    hdr->size   = size;
    hdr->in_use = in_use;
    block_footer_t *ftr = FOOTER(hdr);
    ftr->size   = size;
    ftr->in_use = in_use;
}

/* Is hdr within the current heap? */
static int in_heap(block_header_t *hdr)
{
    return heap_start != NULL
        && (void *)hdr >= heap_start
        && (void *)hdr < sbrk(0);
}

/* ── sbrk: extend heap by size bytes of user data ───────────────────────── */

static block_header_t *extend_heap(size_t size)
{
    size_t total = BLOCK_OVERHEAD + size;
    void *raw = sbrk((intptr_t)total);
    if (raw == (void *)-1)
        return NULL;

    if (heap_start == NULL)
        heap_start = raw;

    block_header_t *hdr = (block_header_t *)raw;
    set_block(hdr, size, IN_USE);

#ifdef MEM_DEBUG
    hdr->free_magic = 0;
    /* write canary just past user area */
    uint32_t *canary = (uint32_t *)((char *)(hdr + 1) + size) - 1;
    *canary = CANARY_VALUE;
#endif

    return hdr;
}

/* ── Coalesce: merge free neighbors after a free() ──────────────────────── */

static block_header_t *coalesce(block_header_t *hdr)
{
    /* -- next block -- */
    block_header_t *next = NEXT_HDR(hdr);
    int next_free = in_heap(next) && !next->in_use;

    /* -- prev block -- */
    int prev_free = 0;
    block_header_t *prev = NULL;
    if ((void *)hdr > heap_start) {
        block_footer_t *pf = PREV_FOOTER(hdr);
        if (!pf->in_use) {
            prev = PREV_HDR(hdr);
            prev_free = in_heap(prev);
        }
    }

    size_t new_size = hdr->size;

    if (next_free)
        new_size += BLOCK_OVERHEAD + next->size;

    if (prev_free) {
        new_size += BLOCK_OVERHEAD + prev->size;
        hdr = prev;   /* merged block starts at prev */
    }

    set_block(hdr, new_size, 0);
    return hdr;
}

/* ── Split: carve a smaller used block from a free one ──────────────────── */

static void split_block(block_header_t *hdr, size_t size)
{
    size_t remainder = hdr->size - size - BLOCK_OVERHEAD;
    if (remainder < MIN_BLOCK_SIZE + BLOCK_OVERHEAD)
        return;   /* not worth splitting */

    /* used portion */
    set_block(hdr, size, IN_USE);

    /* free remainder */
    block_header_t *rest = NEXT_HDR(hdr);
    set_block(rest, remainder, 0);
}

/* ── mem_malloc ─────────────────────────────────────────────────────────── */

void *mem_malloc(size_t size)
{
    if (size == 0)
        return NULL;

    size = ALIGN(size);

    /* Large allocation → mmap */
    if (size >= MMAP_THRESHOLD) {
        size_t total = BLOCK_OVERHEAD + size;
        void *raw = mmap(NULL, total,
                         PROT_READ | PROT_WRITE,
                         MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (raw == MAP_FAILED)
            return NULL;
        block_header_t *hdr = (block_header_t *)raw;
        set_block(hdr, size, MMAP_FLAG);
        return (void *)(hdr + 1);
    }

    /* Search implicit free list (first fit) */
    if (heap_start) {
        block_header_t *hdr = (block_header_t *)heap_start;
        while (in_heap(hdr)) {
            if (!hdr->in_use && hdr->size >= size) {
                split_block(hdr, size);
                hdr->in_use = IN_USE;
                FOOTER(hdr)->in_use = IN_USE;

#ifdef MEM_DEBUG
                hdr->free_magic = 0;
                uint32_t *canary = (uint32_t *)((char *)(hdr + 1) + hdr->size) - 1;
                *canary = CANARY_VALUE;
#endif
                return (void *)(hdr + 1);
            }
            hdr = NEXT_HDR(hdr);
        }
    }

    /* No fit — grow heap */
    block_header_t *hdr = extend_heap(size);
    if (!hdr)
        return NULL;
    return (void *)(hdr + 1);
}

/* ── mem_free ───────────────────────────────────────────────────────────── */

void mem_free(void *ptr)
{
    if (!ptr)
        return;

    block_header_t *hdr = HDR(ptr);

    /* mmap block → munmap directly */
    if (hdr->in_use == MMAP_FLAG) {
        munmap(hdr, BLOCK_OVERHEAD + hdr->size);
        return;
    }

#ifdef MEM_DEBUG
    /* Double-free check */
    if (hdr->free_magic == FREE_MAGIC)
        ALLOC_ABORT("double free detected at %p", ptr);

    /* Canary check */
    uint32_t *canary = (uint32_t *)((char *)(hdr + 1) + hdr->size) - 1;
    if (*canary != CANARY_VALUE)
        ALLOC_ABORT("heap corruption (buffer overflow) detected at %p", ptr);

    hdr->free_magic = FREE_MAGIC;
#endif

    set_block(hdr, hdr->size, 0);
    coalesce(hdr);
}

/* ── mem_calloc ─────────────────────────────────────────────────────────── */

void *mem_calloc(size_t nmemb, size_t size)
{
    if (nmemb == 0 || size == 0)
        return NULL;

    /* overflow check */
    if (size != 0 && nmemb > (size_t)-1 / size)
        return NULL;

    size_t total = nmemb * size;
    void *ptr = mem_malloc(total);
    if (ptr)
        memset(ptr, 0, total);
    return ptr;
}

/* ── mem_realloc ─────────────────────────────────────────────────────────── */

void *mem_realloc(void *ptr, size_t new_size)
{
    /* realloc(NULL, n) ≡ malloc(n) */
    if (!ptr)
        return mem_malloc(new_size);

    /* realloc(ptr, 0) ≡ free(ptr) */
    if (new_size == 0) {
        mem_free(ptr);
        return NULL;
    }

    block_header_t *hdr = HDR(ptr);
    size_t old_size = hdr->size;
    new_size = ALIGN(new_size);

    /* Shrink in place */
    if (new_size <= old_size) {
        split_block(hdr, new_size);
        return ptr;
    }

    /* Try to absorb next free block */
    block_header_t *next = NEXT_HDR(hdr);
    if (in_heap(next) && !next->in_use) {
        size_t combined = old_size + BLOCK_OVERHEAD + next->size;
        if (combined >= new_size) {
            set_block(hdr, combined, IN_USE);
            split_block(hdr, new_size);
            return ptr;
        }
    }

    /* Allocate new, copy, free old */
    void *new_ptr = mem_malloc(new_size);
    if (!new_ptr)
        return NULL;
    memcpy(new_ptr, ptr, old_size < new_size ? old_size : new_size);
    mem_free(ptr);
    return new_ptr;
}

/* ── Debug dump ─────────────────────────────────────────────────────────── */

#ifdef MEM_DEBUG
void mem_debug_dump(void)
{
    fprintf(stderr, "\n── heap dump ──────────────────────────────\n");
    if (!heap_start) {
        fprintf(stderr, "  (empty)\n");
        return;
    }
    block_header_t *hdr = (block_header_t *)heap_start;
    int i = 0;
    while (in_heap(hdr)) {
        fprintf(stderr, "  [%d] addr=%p  size=%-6zu  %s\n",
                i++, (void *)(hdr + 1), hdr->size,
                hdr->in_use == MMAP_FLAG ? "mmap"
              : hdr->in_use              ? "USED"
                                         : "free");
        hdr = NEXT_HDR(hdr);
    }
    fprintf(stderr, "── brk=%p ─────────────────────────────────\n\n", sbrk(0));
}
#endif
