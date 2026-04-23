#include "../include/femto.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>

/* -------------------------------------------------------------------------
 * Fixed-block memory pool allocator
 *
 * Guarantees O(1) alloc and free with zero fragmentation.
 * All blocks are the same size. Free list is a singly-linked list
 * threaded directly through the free blocks (no metadata overhead).
 * ------------------------------------------------------------------------- */

FemtoStatus pool_init(FemtoPool *p, size_t block_size, int num_blocks) {
    if (!p || block_size == 0 || num_blocks <= 0) return FEMTO_ERR_INVALID;

    /* Block must be large enough to hold a pointer for the free list */
    if (block_size < sizeof(PoolBlock)) block_size = sizeof(PoolBlock);

    p->block_size   = block_size;
    p->total_blocks = num_blocks;
    p->free_blocks  = num_blocks;

    p->memory = (uint8_t *)malloc(block_size * num_blocks);
    if (!p->memory) return FEMTO_ERR_NOMEM;

    pthread_mutex_init(&p->lock, NULL);

    /* Build the free list by threading pointers through the raw memory */
    p->free_list = (PoolBlock *)p->memory;
    PoolBlock *cur = p->free_list;
    for (int i = 1; i < num_blocks; i++) {
        cur->next = (PoolBlock *)(p->memory + i * block_size);
        cur = cur->next;
    }
    cur->next = NULL;

    return FEMTO_OK;
}

void *pool_alloc(FemtoPool *p) {
    if (!p) return NULL;

    pthread_mutex_lock(&p->lock);

    if (!p->free_list) {
        pthread_mutex_unlock(&p->lock);
        fprintf(stderr, "[mempool] out of blocks (block_size=%zu)\n",
                p->block_size);
        return NULL;
    }

    PoolBlock *block = p->free_list;
    p->free_list     = block->next;
    p->free_blocks--;

    pthread_mutex_unlock(&p->lock);

    /* Zero the block before returning -- mimic calloc semantics */
    memset(block, 0, p->block_size);
    return (void *)block;
}

void pool_free(FemtoPool *p, void *ptr) {
    if (!p || !ptr) return;

    /* Bounds check -- ptr must fall within the pool's memory region */
    uint8_t *byte_ptr = (uint8_t *)ptr;
    if (byte_ptr < p->memory ||
        byte_ptr >= p->memory + p->block_size * p->total_blocks) {
        fprintf(stderr, "[mempool] pool_free: pointer out of range\n");
        return;
    }

    /* Alignment check */
    size_t offset = byte_ptr - p->memory;
    if (offset % p->block_size != 0) {
        fprintf(stderr, "[mempool] pool_free: misaligned pointer\n");
        return;
    }

    pthread_mutex_lock(&p->lock);

    PoolBlock *block = (PoolBlock *)ptr;
    block->next      = p->free_list;
    p->free_list     = block;
    p->free_blocks++;

    pthread_mutex_unlock(&p->lock);
}

int pool_free_count(FemtoPool *p) {
    if (!p) return 0;
    pthread_mutex_lock(&p->lock);
    int n = p->free_blocks;
    pthread_mutex_unlock(&p->lock);
    return n;
}

void pool_destroy(FemtoPool *p) {
    if (!p) return;
    pthread_mutex_lock(&p->lock);
    free(p->memory);
    p->memory    = NULL;
    p->free_list = NULL;
    pthread_mutex_unlock(&p->lock);
    pthread_mutex_destroy(&p->lock);
}
