#pragma once

#include "core/defines.h"
#include "core/containers/view.h"
#include "core/math/u32.h"
#include "core/memory/allocator.h"

struct Sha256
{
	U8 bytes[32];
};

// 32 bit Fowler-Noll-Vo hash.
inline static U64
hash_fnv_x32(const void *key, U64 key_length)
{
	const U32 p = 16777619U;
	U32 hash    = 2166136261U;

	const U8 *data = (const U8 *)key;
	for (U64 i = 0; i < key_length; ++i)
		hash = (hash ^ data[i]) * p;

	hash += hash << 13;
	hash ^= hash >> 7;
	hash += hash << 3;
	hash ^= hash >> 17;
	hash += hash << 5;
	return hash;
}

inline static Sha256
hash_sha256(View<const U8> bytes)
{
	//
	// SHA-256 processes 64-byte blocks in big-endian word order. Read
	// complete blocks directly and pad only the last one or two on the stack.
	//
	constexpr U32 BLOCK_SIZE = 64;
	constexpr auto compress = [](U32 *state, const U8 *block) {
		constexpr U32 ROUND_COUNT = 64;
		constexpr U32 K[ROUND_COUNT] = {
			0x428A2F98, 0x71374491, 0xB5C0FBCF, 0xE9B5DBA5, 0x3956C25B, 0x59F111F1, 0x923F82A4, 0xAB1C5ED5,
			0xD807AA98, 0x12835B01, 0x243185BE, 0x550C7DC3, 0x72BE5D74, 0x80DEB1FE, 0x9BDC06A7, 0xC19BF174,
			0xE49B69C1, 0xEFBE4786, 0x0FC19DC6, 0x240CA1CC, 0x2DE92C6F, 0x4A7484AA, 0x5CB0A9DC, 0x76F988DA,
			0x983E5152, 0xA831C66D, 0xB00327C8, 0xBF597FC7, 0xC6E00BF3, 0xD5A79147, 0x06CA6351, 0x14292967,
			0x27B70A85, 0x2E1B2138, 0x4D2C6DFC, 0x53380D13, 0x650A7354, 0x766A0ABB, 0x81C2C92E, 0x92722C85,
			0xA2BFE8A1, 0xA81A664B, 0xC24B8B70, 0xC76C51A3, 0xD192E819, 0xD6990624, 0xF40E3585, 0x106AA070,
			0x19A4C116, 0x1E376C08, 0x2748774C, 0x34B0BCB5, 0x391C0CB3, 0x4ED8AA4A, 0x5B9CCA4F, 0x682E6FF3,
			0x748F82EE, 0x78A5636F, 0x84C87814, 0x8CC70208, 0x90BEFFFA, 0xA4506CEB, 0xBEF9A3F7, 0xC67178F2
		};

		U32 words[ROUND_COUNT];
		for (U32 i = 0; i < BLOCK_SIZE / sizeof(U32); ++i)
		{
			const U8 *word = block + i * sizeof(U32);
			words[i] = (U32(word[0]) << 24) | (U32(word[1]) << 16) | (U32(word[2]) << 8) | word[3];
		}

		for (U32 i = BLOCK_SIZE / sizeof(U32); i < ROUND_COUNT; ++i)
		{
			U32 x = words[i - 15];
			U32 y = words[i - 2];
			U32 s0 = u32_rotate_right(x, 7) ^ u32_rotate_right(x, 18) ^ (x >> 3);
			U32 s1 = u32_rotate_right(y, 17) ^ u32_rotate_right(y, 19) ^ (y >> 10);
			words[i] = words[i - 16] + s0 + words[i - 7] + s1;
		}

		U32 a = state[0], b = state[1], c = state[2], d = state[3];
		U32 e = state[4], f = state[5], g = state[6], h = state[7];
		for (U32 i = 0; i < ROUND_COUNT; ++i)
		{
			U32 sum0 = u32_rotate_right(a, 2) ^ u32_rotate_right(a, 13) ^ u32_rotate_right(a, 22);
			U32 sum1 = u32_rotate_right(e, 6) ^ u32_rotate_right(e, 11) ^ u32_rotate_right(e, 25);
			U32 choice = (e & f) ^ (~e & g);
			U32 majority = (a & b) ^ (a & c) ^ (b & c);
			U32 t1 = h + sum1 + choice + K[i] + words[i];
			U32 t2 = sum0 + majority;
			h = g;
			g = f;
			f = e;
			e = d + t1;
			d = c;
			c = b;
			b = a;
			a = t1 + t2;
		}

		state[0] += a;
		state[1] += b;
		state[2] += c;
		state[3] += d;
		state[4] += e;
		state[5] += f;
		state[6] += g;
		state[7] += h;
	};

	U32 state[] = {
		0x6A09E667, 0xBB67AE85, 0x3C6EF372, 0xA54FF53A,
		0x510E527F, 0x9B05688C, 0x1F83D9AB, 0x5BE0CD19
	};

	U64 offset = 0;
	while (bytes.count - offset >= BLOCK_SIZE)
	{
		compress(state, bytes.data + offset);
		offset += BLOCK_SIZE;
	}

	//
	// Append a single set bit followed by enough zeros for the original
	// length in bits to occupy the final eight bytes of the last block.
	//
	constexpr U8 PADDING = 0x80;
	U64 bit_count = bytes.count * 8;
	U64 remaining = bytes.count - offset;
	U8 tail[2 * BLOCK_SIZE] = {};
	if (remaining)
		memory::copy(tail, bytes.data + offset, remaining);
	tail[remaining] = PADDING;

	U64 size = remaining + 1 + sizeof(bit_count) <= BLOCK_SIZE ? BLOCK_SIZE : 2 * BLOCK_SIZE;
	for (U32 i = 0; i < sizeof(bit_count); ++i)
		tail[size - 1 - i] = (U8)(bit_count >> (i * 8));

	compress(state, tail);
	if (size > BLOCK_SIZE)
		compress(state, tail + BLOCK_SIZE);

	Sha256 digest;
	for (U32 i = 0; i < count_of(state); ++i)
	{
		U8 *word = digest.bytes + i * sizeof(U32);
		word[0] = (U8)(state[i] >> 24);
		word[1] = (U8)(state[i] >> 16);
		word[2] = (U8)(state[i] >> 8);
		word[3] = (U8)state[i];
	}

	return digest;
}

template <typename T>
inline static U64
hash(const T &)
{
	static_assert(sizeof(T) == 0, "There is no 'u64 hash(const T &)' function overload defined for this type.");
	return 0;
}

template <typename T>
inline static U64
hash(T *key)
{
	//
	// Mix upper address bits into the low bits used by power-of-two hash tables.
	// Aligned arena allocations otherwise cluster in the same few buckets.
	//
	U64 value = U64(key);
	value ^= value >> 30;
	value *= 0xbf58476d1ce4e5b9ULL;
	value ^= value >> 27;
	value *= 0x94d049bb133111ebULL;
	value ^= value >> 31;
	return value;
}

inline static U64
hash(bool key)
{
	return U64(key);
}

inline static U64
hash(char key)
{
	return U64(key);
}

inline static U64
hash(I8 key)
{
	return U64(key);
}

inline static U64
hash(I16 key)
{
	return U64(key);
}

inline static U64
hash(I32 key)
{
	return U64(key);
}

inline static U64
hash(I64 key)
{
	return U64(key);
}

inline static U64
hash(U8 key)
{
	return U64(key);
}

inline static U64
hash(U16 key)
{
	return U64(key);
}

inline static U64
hash(U32 key)
{
	return U64(key);
}

inline static U64
hash(U64 key)
{
	return U64(key);
}

inline static U64
hash(F32 key)
{
	return hash_fnv_x32(&key, sizeof(F32));
}

inline static U64
hash(F64 key)
{
	return hash_fnv_x32(&key, sizeof(F64));
}

inline static U64
hash(const String_View &self)
{
	return hash_fnv_x32(self.data, self.count);
}