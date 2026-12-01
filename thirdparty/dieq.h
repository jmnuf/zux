/**
MIT License

Copyright (c) 2025 Jose Marco Nufio

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/

#ifndef _DIEQ_H
#define _DIEQ_H

#ifndef NULL
#  define NULL ((void*)0)
#endif // NULL

#ifndef __bool_true_false_are_defined
#  define __bool_true_false_are_defined 1
#  define bool _Bool
#  define true 1
#  define false 0
#endif // __bool_true_false_are_defined

typedef __SIZE_TYPE__ dieq_uisz;
typedef unsigned char dieq_byte;

void *dieq_mem_set(void *ptr, dieq_byte b, dieq_uisz count);
void *dieq_mem_cpy(void *restrict dst, void *restrict src, dieq_uisz count);

typedef void *(*Dieq_Mem_Alloc)(dieq_uisz bytes_count);
typedef void (*Dieq_Mem_Free)(void *data);

typedef struct {
  Dieq_Mem_Alloc alloc;
  Dieq_Mem_Free  free;
} Dieq_Allocator;

void dieq_global_setup(void *start, void *end);

#ifdef __wasm__

void dieq_wasm_init(void);

#endif // __wasm__

void *dieq_alloc(dieq_uisz size);

void dieq_free(void *ptr);

void *dieq_realloc(void *ptr, dieq_uisz new_size);

typedef struct {
  void *start;
  void *end;
  void *head;
} Dieq_Memory;

void *dieq_mem_alloc(Dieq_Memory *mem, dieq_uisz size);
void dieq_mem_free(Dieq_Memory *mem, void *ptr);
void *dieq_mem_realloc(Dieq_Memory *mem, void *ptr, dieq_uisz new_size);


typedef struct {
  dieq_byte *buf;
  dieq_uisz idx;
  dieq_uisz cap;
  Dieq_Allocator allocator;
} Dieq_Arena;

bool dieq_arena_init(Dieq_Arena *arena, dieq_uisz capacity);

bool dieq_arena_init_with_allocator(Dieq_Arena *arena, dieq_uisz capacity, Dieq_Allocator allocator);

bool dieq_arena_init_from_buffer(Dieq_Arena *arena, void *buf, dieq_uisz buf_len);

bool dieq_arena_deinit(Dieq_Arena *arena);

void *dieq_arena_alloc(Dieq_Arena *arena, dieq_uisz size);

dieq_uisz dieq_arena_save_point(Dieq_Arena *arena);

void dieq_arena_restore_point(Dieq_Arena *arena, dieq_uisz save_point);

typedef struct Dieq_Pool_Node Dieq_Pool_Node;

struct Dieq_Pool_Node {
  Dieq_Pool_Node *next;
  dieq_byte data[];
};

typedef struct {
  void *buf;
  Dieq_Pool_Node *inactive_list_head;
  Dieq_Pool_Node *active_list_head;
  dieq_uisz item_size;
  dieq_uisz cap;
  Dieq_Allocator allocator;
} Dieq_Pool;

bool dieq_pool_init(Dieq_Pool *pool, dieq_uisz item_size, dieq_uisz capacity);

bool dieq_pool_init_with_allocator(Dieq_Pool *pool, dieq_uisz item_size, dieq_uisz capacity, Dieq_Allocator allocator);

bool dieq_pool_init_from_buffer(Dieq_Pool *pool, void *buf, dieq_uisz buf_len, dieq_uisz item_size);

bool dieq_pool_deinit(Dieq_Pool *pool);

void *dieq_pool_request(Dieq_Pool *pool);

void dieq_pool_release(Dieq_Pool *pool, void *item);

void dieq_pool_clear(Dieq_Pool *pool);

dieq_uisz dieq_pool_count_inactive_nodes(Dieq_Pool *pool);

dieq_uisz dieq_pool_count_active_nodes(Dieq_Pool *pool);

#define dieq_pool_foreach(node, pool) for (Dieq_Pool_Node *node = pool->active_list_head; node != NULL; node = (node)->next)

#endif // _DIEQ_H

#ifdef DIEQ_IMPLEMENTATION

typedef struct {
  void *next;
  void *prev;
  dieq_uisz size;
  dieq_byte data[]; // User data pointer
} Dieq__Block_Header;

static void *dieq__global_start = NULL;
static void *dieq__global_end   = NULL;
static void *dieq__global_head  = NULL;

static inline dieq_uisz dieq__align_forward(dieq_uisz n) {
  const dieq_uisz alignment = sizeof(void*);
  return ((n + (alignment - 1)) & ~(alignment - 1));
}

void *dieq_mem_set(void *ptr, dieq_byte b, dieq_uisz count) {
  dieq_byte *data = (dieq_byte*)ptr;
  for (dieq_uisz i = 0; i < count; ++i) {
    data[i] = b;
  }
  return ptr;
}

void *dieq_mem_cpy(void *restrict dst, void *restrict src, dieq_uisz count) {
  dieq_byte *dst_buf = (dieq_byte*)dst;
  dieq_byte *src_buf = (dieq_byte*)src;
  for (dieq_uisz i = 0; i < count; ++i) dst_buf[i] = src_buf[i];
  return dst;
}

void dieq_global_setup(void *start, void *end) {
  if (dieq__global_start == start) {
    if (end > dieq__global_end) {
      dieq_uisz sz = (dieq_uisz)((dieq_uisz)end - (dieq_uisz)dieq__global_end);
      dieq_mem_set(dieq__global_end, 0, sz);
    }

    dieq__global_end = end;
    return;
  }

  dieq__global_start = start;
  dieq__global_end = end;
  dieq__global_head = NULL;

  dieq_mem_set(start, 0, (dieq_uisz)end - (dieq_uisz)start);
}

#ifdef __wasm__

// Provided by Clang
extern unsigned char __heap_base;
extern unsigned char __heap_end;

void dieq_wasm_init(void) {
  dieq_global_setup(&__heap_base, &__heap_end);
}

#endif // __wasm__

Dieq__Block_Header *dieq__mem_find_space(Dieq_Memory *mem, dieq_uisz desired_capacity) {
  dieq_uisz required_capacity = dieq__align_forward(desired_capacity);

  if (mem->head == NULL) {
    dieq_uisz total_capacity = (dieq_uisz)mem->end - (dieq_uisz)mem->start;
    if (required_capacity > total_capacity) return NULL;

    Dieq__Block_Header *space_header = (Dieq__Block_Header*)mem->start;
    space_header->size = required_capacity;
    space_header->next = NULL;
    space_header->prev = NULL;
    return space_header;
  }

  if (mem->head > mem->start) {
    if ((dieq_byte*)mem->start + required_capacity <= (dieq_byte*)mem->head) {
      Dieq__Block_Header *old_head = mem->head;
      Dieq__Block_Header *space_header = (Dieq__Block_Header*)mem->start;
      space_header->size = required_capacity;
      space_header->next = mem->head;
      space_header->prev = NULL;
      mem->head = space_header;
      old_head->prev = space_header;
      return space_header;
    }
  }

  Dieq__Block_Header *node = (Dieq__Block_Header*)mem->head;

  while (node) {
    dieq_byte *space = (dieq_byte*)node + node->size;

    if (node->next == NULL ) {
      if (space + required_capacity <= (dieq_byte*)mem->end) {
        Dieq__Block_Header *space_header = (Dieq__Block_Header*)space;
        space_header->size = required_capacity;
        space_header->next = NULL;
        space_header->prev = node;
        node->next = space_header;
        return space_header;
      }

      return NULL;
    }

    if (space < (dieq_byte*)node->next) {
      dieq_uisz diff = (dieq_byte*)node->next - space;
      if (diff >= required_capacity) {
        Dieq__Block_Header *next = node->next;
        Dieq__Block_Header *space_header = (Dieq__Block_Header*)space;
        space_header->size = required_capacity;
        space_header->next = next;
        space_header->prev = node;
        node->next = space_header;
        next->prev = space_header;
        return space_header;
      }
    }

    node = node->next;
  }

  return NULL;
}

Dieq__Block_Header *dieq__find_space(dieq_uisz desired_capacity) {
  dieq_uisz required_capacity = dieq__align_forward(desired_capacity);

  if (dieq__global_head == NULL) {
    dieq_uisz total_capacity = (dieq_uisz)dieq__global_end - (dieq_uisz)dieq__global_start;
    if (required_capacity > total_capacity) return NULL;

    Dieq__Block_Header *space_header = (Dieq__Block_Header*)dieq__global_start;
    space_header->size = required_capacity;
    space_header->next = NULL;
    space_header->prev = NULL;
    return space_header;
  }

  if (dieq__global_head > dieq__global_start) {
    if ((dieq_byte*)dieq__global_start + required_capacity <= (dieq_byte*)dieq__global_head) {
      Dieq__Block_Header *old_head = dieq__global_head;
      Dieq__Block_Header *space_header = (Dieq__Block_Header*)dieq__global_start;
      space_header->size = required_capacity;
      space_header->next = dieq__global_head;
      space_header->prev = NULL;
      dieq__global_head = space_header;
      old_head->prev = space_header;
      return space_header;
    }
  }

  Dieq__Block_Header *node = (Dieq__Block_Header*)dieq__global_head;

  while (node) {
    dieq_byte *space = (dieq_byte*)node + node->size;

    if (node->next == NULL ) {
      if (space + required_capacity <= (dieq_byte*)dieq__global_end) {
        Dieq__Block_Header *space_header = (Dieq__Block_Header*)space;
        space_header->size = required_capacity;
        space_header->next = NULL;
        space_header->prev = node;
        node->next = space_header;
        return space_header;
      }

      return NULL;
    }

    if (space < (dieq_byte*)node->next) {
      dieq_uisz diff = (dieq_byte*)node->next - space;
      if (diff >= required_capacity) {
        Dieq__Block_Header *next = node->next;
        Dieq__Block_Header *space_header = (Dieq__Block_Header*)space;
        space_header->size = required_capacity;
        space_header->next = next;
        space_header->prev = node;
        node->next = space_header;
        next->prev = space_header;
        return space_header;
      }
    }

    node = node->next;
  }

  return NULL;
}
bool dieq__mem_node_exists(Dieq_Memory *mem, void *n) {
  Dieq__Block_Header *node = (Dieq__Block_Header*)mem->head;
  while (node) {
    if (node == n) return true;
    node = node->next;
  }
  return false;
}
bool dieq__node_exists(void *n) {
  Dieq__Block_Header *node = (Dieq__Block_Header*)dieq__global_head;
  while (node) {
    if (node == n) return true;
    node = node->next;
  }
  return false;
}

void *dieq_alloc(dieq_uisz size) {
  Dieq__Block_Header *header = dieq__find_space(sizeof(Dieq__Block_Header) + size);
  if (header == NULL) return NULL;

  if (dieq__global_head == NULL) dieq__global_head = header;
  dieq_uisz total_size = header->size;

  void *user_ptr = header->data;
  dieq_mem_set(user_ptr, 0, total_size - sizeof(*header));

  return user_ptr;
}

void dieq_free(void *ptr) {
  if (ptr <= dieq__global_start || ptr >= dieq__global_end) {
    return; // Maybe should print something here?
  }

  dieq_byte *usr_ptr = (dieq_byte*)ptr;
  Dieq__Block_Header *header = (Dieq__Block_Header*)(usr_ptr - sizeof(*header));
  if (!dieq__node_exists(header)) {
    // An error should be presented here since the pointer looks valid but it's not a known node
    return;
  }

  Dieq__Block_Header *prev = header->prev;
  Dieq__Block_Header *next = header->next;
  if (prev) prev->next = next;
  else dieq__global_head = next;
  if (next) next->prev = prev;
}

void *dieq_realloc(void *old_ptr, dieq_uisz new_size) {
  void *new_ptr = dieq_alloc(new_size);
  if (old_ptr == NULL) return new_ptr;
  if (new_ptr == NULL) return NULL;

  Dieq__Block_Header *old_header = (Dieq__Block_Header*)((dieq_byte*)old_ptr - sizeof(Dieq__Block_Header));
  dieq_uisz old_size = old_header->size - sizeof(Dieq__Block_Header);

  dieq_uisz smaller_size = old_size < new_size ? old_size : new_size;
  dieq_mem_cpy(new_ptr, old_ptr, smaller_size);

  dieq_free(old_ptr);

  return new_ptr;
}

void *dieq_mem_alloc(Dieq_Memory *mem, dieq_uisz size) {
  Dieq__Block_Header *header = dieq__mem_find_space(mem, sizeof(Dieq__Block_Header) + size);
  if (header == NULL) return NULL;

  if (mem->head == NULL) mem->head = header;
  dieq_uisz total_size = header->size;

  void *user_ptr = header->data;
  dieq_mem_set(user_ptr, 0, total_size - sizeof(*header));

  return user_ptr;
}
void dieq_mem_free(Dieq_Memory *mem, void *ptr) {
  if (ptr < mem->start || ptr >= mem->end) {
    return; // Maybe should print something here?
  }

  dieq_byte *usr_ptr = (dieq_byte*)ptr;
  Dieq__Block_Header *header = (Dieq__Block_Header*)(usr_ptr - sizeof(*header));
  if (!dieq__mem_node_exists(mem, header)) {
    // An error should be presented here since the pointer looks valid but it's not a known node
    return;
  }

  Dieq__Block_Header *prev = header->prev;
  Dieq__Block_Header *next = header->next;
  if (prev) prev->next = next;
  else mem->head = next;
  if (next) next->prev = prev;
}
void *dieq_mem_realloc(Dieq_Memory *mem, void *old_ptr, dieq_uisz new_size) {
  void *new_ptr = dieq_mem_alloc(mem, new_size);
  if (old_ptr == NULL) return new_ptr;
  if (new_ptr == NULL) return NULL;

  Dieq__Block_Header *old_header = (Dieq__Block_Header*)((dieq_byte*)old_ptr - sizeof(Dieq__Block_Header));
  dieq_uisz old_size = old_header->size - sizeof(Dieq__Block_Header);

  dieq_uisz smaller_size = old_size < new_size ? old_size : new_size;
  dieq_mem_cpy(new_ptr, old_ptr, smaller_size);

  dieq_mem_free(mem, old_ptr);

  return new_ptr;
}

void dieq__no_op_allocator_free(void *data) {
  (void)data;
}

bool dieq_arena_init(Dieq_Arena *arena, dieq_uisz capacity) {
  void *buf = dieq_alloc(capacity);
  if (buf == NULL) return false;

  dieq_mem_set(arena, 0, sizeof(*arena));
  arena->buf = buf;
  arena->cap = capacity;
  arena->allocator.alloc = dieq_alloc;
  arena->allocator.free = dieq_free;

  return true;
}


bool dieq_arena_init_with_allocator(Dieq_Arena *arena, dieq_uisz capacity, Dieq_Allocator allocator) {
  if (allocator.alloc == NULL) return false;
  if (allocator.free == NULL) return false;

  void *buf = allocator.alloc(capacity);
  if (buf == NULL) return false;

  dieq_mem_set(arena, 0, sizeof(*arena));
  arena->buf = buf;
  arena->cap = capacity;
  arena->allocator = allocator;

  return true;
}

bool dieq_arena_init_from_buffer(Dieq_Arena *arena, void *buf, dieq_uisz buf_len) {
  if (buf == NULL || buf_len == 0) return false;

  dieq_mem_set(arena, 0, sizeof(*arena));
  arena->buf = buf;
  arena->cap = buf_len;
  arena->allocator.free = dieq__no_op_allocator_free;

  return true;
}

void *dieq_arena_alloc(Dieq_Arena *arena, dieq_uisz size) {
  if (arena->idx + size > arena->cap) return NULL;
  void *ptr = arena->buf + arena->idx;
  arena->idx += size;
  return ptr;
}

dieq_uisz dieq_arena_save_point(Dieq_Arena *arena) {
  return arena->idx;
}

void dieq_arena_restore_point(Dieq_Arena *arena, dieq_uisz save_point) {
  arena->idx = save_point;
}

bool dieq_arena_deinit(Dieq_Arena *arena) {
  if (arena->buf) {
    if (arena->allocator.free == NULL) return false;
    arena->allocator.free(arena->buf);
  }

  dieq_mem_set(arena, 0, sizeof(*arena));
  return true;
}


void dieq__pool_setup_headers(dieq_uisz single, void *base, void *end) {
  for (dieq_byte *p = base; p < (dieq_byte*)end; p += single) {
    Dieq_Pool_Node *node = (Dieq_Pool_Node*)p;
    Dieq_Pool_Node *next = (Dieq_Pool_Node*)(p + single);
    node->next = next >= (Dieq_Pool_Node*)end ? NULL : next;
  }
}

bool dieq_pool_init(Dieq_Pool *pool, dieq_uisz item_size, dieq_uisz capacity) {
  if (capacity == 0 || item_size == 0) return false;
  Dieq_Allocator allocator = {
    .alloc = dieq_alloc,
    .free = dieq_free,
  };

  return dieq_pool_init_with_allocator(pool, item_size, capacity, allocator);
}

bool dieq_pool_init_with_allocator(Dieq_Pool *pool, dieq_uisz item_size, dieq_uisz capacity, Dieq_Allocator allocator) {
  if (item_size == 0 || capacity == 0) return false;
  if (allocator.alloc == NULL || allocator.free == NULL) return false;

  dieq_uisz single = dieq__align_forward(sizeof(Dieq_Pool_Node) + item_size);
  dieq_uisz bytes_count = single * capacity;

  dieq_byte *buf = (dieq_byte*)allocator.alloc(bytes_count);
  if (buf == NULL) return false;

  dieq_byte *data = (dieq_byte*)buf;
  dieq__pool_setup_headers(single, data, data + (capacity * single));

  dieq_mem_set(pool, 0, sizeof(*pool));
  pool->buf = data;
  pool->inactive_list_head = (Dieq_Pool_Node*)buf;
  pool->item_size = item_size;
  pool->cap = capacity;
  pool->allocator = allocator;

  return true;
}

bool dieq_pool_init_from_buffer(Dieq_Pool *pool, void *buf, dieq_uisz buf_len, dieq_uisz item_size) {
  dieq_uisz single = dieq__align_forward(sizeof(Dieq_Pool_Node) + item_size);
  dieq_uisz capacity = buf_len / single;
  if (capacity == 0 || item_size == 0 || buf == NULL) return false;

  dieq_byte *data = (dieq_byte*)buf;
  dieq__pool_setup_headers(single, data, data + (capacity * single));

  dieq_mem_set(pool, 0, sizeof(*pool));
  pool->buf = data;
  pool->inactive_list_head = (Dieq_Pool_Node*)buf;
  pool->item_size = item_size;
  pool->cap = capacity;
  pool->allocator.free = dieq__no_op_allocator_free;

  return true;
}

bool dieq_pool_deinit(Dieq_Pool *pool) {
  if (pool->buf) {
    if (pool->allocator.free == NULL) return false;
    pool->allocator.free(pool->buf);
  }

  dieq_mem_set(pool, 0, sizeof(*pool));
  
  return true;
}

void *dieq_pool_request(Dieq_Pool *pool) {
  if (pool->inactive_list_head == NULL) return NULL;
  Dieq_Pool_Node *header = pool->inactive_list_head;
  pool->inactive_list_head = header->next;
  Dieq_Pool_Node *open_node = pool->active_list_head;
  header->next = open_node;
  pool->active_list_head = header;
  return header->data;
}

void dieq_pool_release(Dieq_Pool *pool, void *item) {
  if (item == NULL) return;
  Dieq_Pool_Node *head = (Dieq_Pool_Node*)((dieq_byte*)item - sizeof(*head));
  if (pool->inactive_list_head == NULL) {
    head->next = NULL;
    pool->inactive_list_head = head;
    return;
  }

   {
     bool is_active = false;
     Dieq_Pool_Node *prev = NULL;
     Dieq_Pool_Node *node = pool->active_list_head;
     while (node) {
       if (node != head) {
         prev = node;
         node = node->next;
         continue;
       }
       is_active = true;
       break;
     }
     if (!is_active) return;
     if (prev) prev->next = node->next;
     else pool->active_list_head = node->next;
   }
  head->next = pool->inactive_list_head;
  pool->inactive_list_head = head;
}

void dieq_pool_clear(Dieq_Pool *pool) {
  dieq_uisz single = dieq__align_forward(sizeof(Dieq_Pool_Node) + pool->item_size);
  dieq_uisz bytes_count = single * pool->cap;
  dieq_byte *end = (dieq_byte*)pool->buf + bytes_count;
  dieq__pool_setup_headers(single, pool->buf, end);
  pool->inactive_list_head = pool->buf;
  pool->active_list_head = NULL;
}

dieq_uisz dieq_pool_count_inactive_nodes(Dieq_Pool *pool) {
  dieq_uisz count = 0;
  Dieq_Pool_Node *node = pool->inactive_list_head;
  while (node) {
    node = node->next;
    count++;
  }
  return count;
}

dieq_uisz dieq_pool_count_active_nodes(Dieq_Pool *pool) {
  dieq_uisz count = 0;
  Dieq_Pool_Node *node = pool->active_list_head;
  while (node) {
    node = node->next;
    count++;
  }
  return count;
}


#endif // DIEQ_IMPLEMENTATION
