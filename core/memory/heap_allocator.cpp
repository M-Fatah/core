#include "core/memory/heap_allocator.h"

#include "core/defer.h"
#include "core/log.h"
#include "core/validate.h"
#include "core/math/u64.h"
#include "core/platform/platform.h"

#if DEBUG
	#include "core/hash.h"
	// TODO(Core): Support mutex initialization without heap allocation.
	#include <mutex>
#endif

#include <stdlib.h>
#include <stdio.h>

#if COMPILER_MSVC
	#include <malloc.h>
#endif

namespace memory
{
#if DEBUG
	inline static constexpr U32 CALLSTACK_MAX_FRAME_COUNT = 20;
	inline static constexpr U64 INITIAL_BUCKET_COUNT = 8;

	struct Heap_Allocator_Allocation
	{
		U64 size;
		void *data;
		void *callstack[CALLSTACK_MAX_FRAME_COUNT];
		U32 callstack_frame_count;
		Heap_Allocator_Allocation *next;
	};

	struct Heap_Allocator_Context
	{
		Heap_Allocator_Allocation **buckets = nullptr;
		U64 count = 0;
		U64 capacity = 0;
		std::mutex mutex;
	};
#endif

	Heap_Allocator::Heap_Allocator()
	{
		#if DEBUG
			Heap_Allocator *self = this;
			self->ctx = ::new Heap_Allocator_Context;
		#endif
	}

	Heap_Allocator::~Heap_Allocator()
	{
		#if DEBUG
			constexpr auto _heap_allocator_log_callstack = [](void **callstack, U32 frame_count) -> void {
				Platform_Callstack_Frame frames[CALLSTACK_MAX_FRAME_COUNT] = {};
				platform_callstack_resolve(callstack, frames, frame_count);

				::fprintf(stderr, "[WARNING]: callstack:\n");
				for (U32 i = 0; i < frame_count; ++i)
				{
					Platform_Callstack_Frame &frame = frames[i];
					::fprintf(
						stderr, "[WARNING]: \t[%2u]: %s, %s:%u\n",
						frame_count - i - 1,
						frame.symbol_found ? frame.symbol : "<SYMBOL NOT FOUND>",
						frame.line_found   ? frame.file   : "<FILE NOT FOUND>",
						frame.line_found   ? frame.line   : 0
					);
				}
			};

			Heap_Allocator *self = this;
			DEFER({
				::free(self->ctx->buckets);
				::delete self->ctx;
			});
			if (self->ctx->count == 0)
				return;

			U64 total_leak_size = 0;

			//
			// Thread-local allocators may already be destroyed during shutdown.
			// Write the report directly so it does not depend on temporary storage.
			//
			::fprintf(stderr, "[WARNING]: Memory leak detected:\n");
			::fprintf(stderr, "[WARNING]: ==================================================================\n");

			for (U64 i = 0; i < self->ctx->capacity; i++)
			{
				Heap_Allocator_Allocation *allocation = self->ctx->buckets[i];
				while (allocation != nullptr)
				{
					::fprintf(stderr, "[WARNING]: size: %llu byte%s\n", (unsigned long long)allocation->size, allocation->size > 1 ? "s" : "");
					_heap_allocator_log_callstack(allocation->callstack, allocation->callstack_frame_count);
					::fprintf(stderr, "[WARNING]: ==================================================================\n");
					total_leak_size += allocation->size;

					Heap_Allocator_Allocation *next = allocation->next;
					::free(allocation);
					allocation = next;
				}
			}

			::fprintf(stderr, "[WARNING]: Total count = %llu and size = %llu byte%s\n", (unsigned long long)self->ctx->count, (unsigned long long)total_leak_size, total_leak_size > 1 ? "s" : "");
		#endif
	}

	Memory_Block
	Heap_Allocator::allocate(U64 size, U64 alignment)
	{
		if (size == 0)
			return Memory_Block{};

		validate(u64_is_power_of_two(alignment), "[HEAP_ALLOCATOR]: Alignment must be a non-zero power of two.");

		// TODO: We now have a compiler.h, maybe add an API there for this?
		#if COMPILER_MSVC
			void *data = ::_aligned_malloc(size, u64_max(alignment, alignof(void *)));
		#else
			void *data = nullptr;
			if (::posix_memalign(&data, u64_max(alignment, alignof(void *)), size) != 0)
				data = nullptr;
		#endif

		if (data == nullptr)
			log_fatal("[HEAP_ALLOCATOR]: Could not allocate memory with size {} alignment {}.", size, alignment);

		#if DEBUG
			Heap_Allocator *self = this;
			Heap_Allocator_Allocation *allocation = (Heap_Allocator_Allocation *)::malloc(sizeof(Heap_Allocator_Allocation));
			if (allocation == nullptr)
				log_fatal("[HEAP_ALLOCATOR]: Could not allocate tracking record.");

			*allocation = Heap_Allocator_Allocation{.size = size, .data = data};
			allocation->callstack_frame_count = platform_callstack_capture(allocation->callstack, CALLSTACK_MAX_FRAME_COUNT);

			self->ctx->mutex.lock();
			DEFER(self->ctx->mutex.unlock());

			if (self->ctx->count == self->ctx->capacity)
			{
				U64 capacity = self->ctx->capacity == 0 ? INITIAL_BUCKET_COUNT : self->ctx->capacity * 2;
				Heap_Allocator_Allocation **buckets = (Heap_Allocator_Allocation **)::calloc(capacity, sizeof(Heap_Allocator_Allocation *));
				if (buckets == nullptr)
					log_fatal("[HEAP_ALLOCATOR]: Could not allocate tracking buckets.");

				for (U64 i = 0; i < self->ctx->capacity; i++)
				{
					Heap_Allocator_Allocation *node = self->ctx->buckets[i];
					while (node != nullptr)
					{
						Heap_Allocator_Allocation *next = node->next;
						U64 index = hash(node->data) & (capacity - 1);
						node->next = buckets[index];
						buckets[index] = node;
						node = next;
					}
				}

				::free(self->ctx->buckets);
				self->ctx->buckets = buckets;
				self->ctx->capacity = capacity;
			}

			U64 index = hash(data) & (self->ctx->capacity - 1);
			allocation->next = self->ctx->buckets[index];
			self->ctx->buckets[index] = allocation;
			++self->ctx->count;
		#endif

		return Memory_Block{data, size};
	}

	void
	Heap_Allocator::deallocate(Memory_Block block)
	{
		if (block.data == nullptr)
			return;

		#if DEBUG
			Heap_Allocator *self = this;
			Heap_Allocator_Allocation *allocation = nullptr;
			{
				self->ctx->mutex.lock();
				DEFER(self->ctx->mutex.unlock());

				Heap_Allocator_Allocation **entry = nullptr;
				if (self->ctx->capacity != 0)
				{
					entry = &self->ctx->buckets[hash(block.data) & (self->ctx->capacity - 1)];
					while (*entry != nullptr && (*entry)->data != block.data)
						entry = &(*entry)->next;
				}

				validate(entry != nullptr && *entry != nullptr, "[HEAP_ALLOCATOR]: Tried to deallocate a block that was not allocated by this allocator.");
				allocation = *entry;
				validate(allocation->size == block.size, "[HEAP_ALLOCATOR]: Deallocated block size does not match allocated block size.");
				*entry = allocation->next;
				--self->ctx->count;
			}

			::free(allocation);
		#endif

		#if COMPILER_MSVC
			::_aligned_free(block.data);
		#else
			::free(block.data);
		#endif
	}

	Heap_Allocator *
	heap_allocator_init()
	{
		return ::new Heap_Allocator;
	}

	void
	heap_allocator_deinit(Heap_Allocator *self)
	{
		::delete self;
	}

	Memory_Block
	heap_allocator_allocate(Heap_Allocator *self, U64 size, U64 alignment)
	{
		return self->allocate(size, alignment);
	}

	void
	heap_allocator_deallocate(Heap_Allocator *self, Memory_Block block)
	{
		self->deallocate(block);
	}

	Allocator *
	heap_allocator()
	{
		static Heap_Allocator allocator;
		return &allocator;
	}
}