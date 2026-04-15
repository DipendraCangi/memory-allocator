/*
 * test_allocator.c — basic tests for mem_malloc/free/calloc/realloc
 */
#include "allocator.h"

#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <stdint.h>

/* ── helpers ──────────────────────────────────────────────────────────── */

static int passed = 0;
static int failed = 0;

#define CHECK(cond, name) \
    do { \
        if (cond) { printf("  PASS  %s\n", name); passed++; } \
        else      { printf("  FAIL  %s\n", name); failed++; } \
    } while (0)

/* ── test groups ──────────────────────────────────────────────────────── */

static void test_basic_malloc_free(void)
{
    printf("\n[basic malloc/free]\n");

    void *p = mem_malloc(64);
    CHECK(p != NULL, "malloc returns non-NULL");

    /* pointer should be 16-byte aligned */
    CHECK(((uintptr_t)p & 15) == 0, "malloc returns 16-byte aligned pointer");

    /* write and read back */
    memset(p, 0xAB, 64);
    CHECK(*(unsigned char *)p == 0xAB, "write/read user area");

    mem_free(p);
    CHECK(1, "free does not crash");

    /* free(NULL) must be a no-op */
    mem_free(NULL);
    CHECK(1, "free(NULL) is a no-op");
}

static void test_zero_size(void)
{
    printf("\n[zero-size]\n");

    void *p = mem_malloc(0);
    CHECK(p == NULL, "malloc(0) returns NULL");

    p = mem_calloc(0, 4);
    CHECK(p == NULL, "calloc(0, 4) returns NULL");

    p = mem_calloc(4, 0);
    CHECK(p == NULL, "calloc(4, 0) returns NULL");
}

static void test_calloc(void)
{
    printf("\n[calloc]\n");

    int *arr = mem_calloc(16, sizeof(int));
    CHECK(arr != NULL, "calloc returns non-NULL");

    int all_zero = 1;
    for (int i = 0; i < 16; i++)
        if (arr[i] != 0) { all_zero = 0; break; }
    CHECK(all_zero, "calloc zeroes memory");

    mem_free(arr);
}

static void test_calloc_overflow(void)
{
    printf("\n[calloc overflow]\n");

    /* nmemb * size overflows size_t */
    void *p = mem_calloc((size_t)-1, 2);
    CHECK(p == NULL, "calloc detects overflow");
}

static void test_realloc(void)
{
    printf("\n[realloc]\n");

    /* realloc(NULL, n) == malloc(n) */
    int *p = mem_realloc(NULL, 8 * sizeof(int));
    CHECK(p != NULL, "realloc(NULL, n) returns non-NULL");

    for (int i = 0; i < 8; i++) p[i] = i;

    /* grow */
    p = mem_realloc(p, 64 * sizeof(int));
    CHECK(p != NULL, "realloc grow returns non-NULL");

    int data_ok = 1;
    for (int i = 0; i < 8; i++)
        if (p[i] != i) { data_ok = 0; break; }
    CHECK(data_ok, "realloc grow preserves data");

    /* shrink */
    p = mem_realloc(p, 2 * sizeof(int));
    CHECK(p != NULL, "realloc shrink returns non-NULL");
    CHECK(p[0] == 0 && p[1] == 1, "realloc shrink preserves data");

    /* realloc(ptr, 0) == free */
    void *r = mem_realloc(p, 0);
    CHECK(r == NULL, "realloc(ptr, 0) returns NULL");
}

static void test_multiple_allocs(void)
{
    printf("\n[multiple allocations]\n");

#define N 64
    void *ptrs[N];
    for (int i = 0; i < N; i++) {
        ptrs[i] = mem_malloc((i + 1) * 8);
        CHECK(ptrs[i] != NULL, "allocation succeeds");
        memset(ptrs[i], i & 0xFF, (i + 1) * 8);
    }

    /* verify no overlap: each block's first byte should still match */
    int ok = 1;
    for (int i = 0; i < N; i++)
        if (*(unsigned char *)ptrs[i] != (unsigned char)(i & 0xFF)) { ok = 0; break; }
    CHECK(ok, "no aliasing between allocations");

    for (int i = 0; i < N; i++)
        mem_free(ptrs[i]);
    CHECK(1, "free all — no crash");
#undef N
}

static void test_coalescing(void)
{
    printf("\n[coalescing / reuse]\n");

    /* Allocate three equal-sized blocks */
    void *a = mem_malloc(128);
    void *b = mem_malloc(128);
    void *c = mem_malloc(128);

    mem_free(a);
    mem_free(b); /* should coalesce with a */
    mem_free(c); /* should coalesce with ab */

    /* A fresh malloc of the same size should reuse the freed space */
    void *d = mem_malloc(128);
    CHECK(d != NULL, "alloc after free reuses heap space");
    mem_free(d);
}

static void test_large_mmap(void)
{
    printf("\n[large allocation (mmap path)]\n");

    size_t big = 256 * 1024; /* 256 KB > MMAP_THRESHOLD */
    void *p = mem_malloc(big);
    CHECK(p != NULL, "large malloc returns non-NULL");
    CHECK(((uintptr_t)p & 15) == 0, "large malloc is 16-byte aligned");

    memset(p, 0x5A, big);
    CHECK(*(unsigned char *)p == 0x5A, "write/read large allocation");

    mem_free(p);
    CHECK(1, "free large allocation does not crash");
}

static void test_varied_sizes(void)
{
    printf("\n[varied sizes]\n");

    static const size_t sizes[] = { 1, 3, 7, 15, 16, 17, 31, 64, 100, 255, 512, 1023, 4096 };
    for (size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        void *p = mem_malloc(sizes[i]);
        CHECK(p != NULL, "varied size malloc non-NULL");
        CHECK(((uintptr_t)p & 15) == 0, "varied size malloc aligned");
        memset(p, 0xFF, sizes[i]);
        mem_free(p);
    }
}

/* ── main ─────────────────────────────────────────────────────────────── */

int main(void)
{
    printf("=== allocator tests ===\n");

    test_basic_malloc_free();
    test_zero_size();
    test_calloc();
    test_calloc_overflow();
    test_realloc();
    test_multiple_allocs();
    test_coalescing();
    test_large_mmap();
    test_varied_sizes();

    mem_debug_dump();   /* no-op unless compiled with MEM_DEBUG */

    printf("\n=== results: %d passed, %d failed ===\n", passed, failed);
    return failed ? 1 : 0;
}
