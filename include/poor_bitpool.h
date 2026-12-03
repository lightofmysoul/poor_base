// SPDX-License-Identifier: MIT
/*
 * Copyright (C) 2026 Aleksandrov Stanislav <lightofmysoul@gmail.com>
 */
#ifndef POOR_BITPOOL_H
#define POOR_BITPOOL_H
#include <stdbit.h>
#include <stdint.h>
#include <string.h>
#include <poor_traits.h>

/* A bitpool is a fixed-size bitmap that finds the first unused bit and returns its index in
 * constant time. Acquiring a bit may branch, but it never loops: within a 64-bit word, the first
 * unused bit is found by counting trailing zeros, and pools larger than 64 bits add one or two
 * levels of summary words to locate the first word with unused bits.
 *
 * This relies on hardware support for counting trailing zeros in one or two instructions.
 * x86-64 and AArch64 always have it, whereas RISC-V requires the Zbb extension. Without hardware
 * support, the compiler falls back to a software routine that may loop, defeating the purpose of
 * a bitpool.
 *
 *  - Initialize a pool with poor_bitpool_init() before use; there is nothing to destroy.
 *    In a zeroed pool, all bits are marked as used.
 *  - poor_bitpool_acquire() returns POOR_BITPOOL_NO_BIT when all bits are used; check for it
 *    before indexing an array with the result.
 *  - No bounds or state checks are performed at runtime: do not release an already unused bit
 *    or pass an out-of-range index.
 *  - Not thread-safe.
 *  - Macro arguments are evaluated at most once.
 *
 * Quick example:
 *
 * 	poor_bitpool_declare(id_pool, 100);       // declare a 100-bit pool type
 *
 * 	static id_pool ids;
 * 	poor_bitpool_init(&ids);                  // mark all bits as unused
 *
 * 	size_t a = poor_bitpool_acquire(&ids);    // 0
 * 	size_t b = poor_bitpool_acquire(&ids);    // 1
 * 	size_t c = poor_bitpool_acquire(&ids);    // 2
 *
 * 	poor_bitpool_release(&ids, b);
 * 	poor_bitpool_release(&ids, a);
 *
 * 	a = poor_bitpool_acquire(&ids);           // 0: always returns the first unused bit
 * 	b = poor_bitpool_acquire(&ids);           // 1
 */

/* Maximum number of bits in a pool (64^3 = 262,144). */
constexpr size_t POOR_BITPOOL_MAX_BITS = 64 * 64 * 64;

/* Returned by poor_bitpool_acquire() when all bits are used. */
constexpr size_t POOR_BITPOOL_NO_BIT = SIZE_MAX;

/* Declares a pool type 'name' with 'count' bits.
 * 'count' must be an integer constant expression from 1 to POOR_BITPOOL_MAX_BITS.
 *
 * Pool size in 64-bit words (including summary levels):
 *  - 1..64 bits:        1
 *  - 65..4096 bits:     1 + ceil(count / 64)
 *  - 4097..262144 bits: 1 + ceil(count / 4096) + ceil(count / 64) */
#define poor_bitpool_declare(name, count) h_bitpool_declare(name, h_bitpool_cat(h_bitpool_tag_, name), count, #count)

/* Initializes (or resets) the pool, marking all bits as unused.
 * Expands to a statement. */
#define poor_bitpool_init(pool) h_bitpool_init(pool)

/* Marks the lowest-indexed unused bit as used and returns its index,
 * or returns POOR_BITPOOL_NO_BIT if all bits are used. */
#define poor_bitpool_acquire(pool) h_bitpool_pick(pool, h_bitpool_acquire)(h_bitpool_bits(pool))

/* Marks the bit at 'index' as unused. */
#define poor_bitpool_release(pool, index) h_bitpool_pick(pool, h_bitpool_release)(h_bitpool_bits(pool), index)

/* Returns true if the bit at 'index' is used, or false otherwise. */
#define poor_bitpool_is_used(pool, index) h_bitpool_pick(pool, h_bitpool_used)(h_bitpool_bits(pool), index)

/* Returns the number of used bits in the pool.
 * For pools larger than 64 bits, this scans from the first to the last word with unused bits;
 * avoid calling it in hot loops. */
#define poor_bitpool_used_count(pool) \
	(h_bitpool_capacity(pool) - h_bitpool_pick(pool, h_bitpool_count_unused)(h_bitpool_bits(pool)))

/* Returns the total number of bits in the pool as an integer constant expression of type size_t. */
#define poor_bitpool_capacity(pool) h_bitpool_capacity(pool)

/****** ------------------------------------------------------------------------------ *******/
/*** Internal implementation details. Not part of the public API; subject to change.       ***/
/****** ------------------------------------------------------------------------------ *******/

#define h_bitpool_cat(a, ...) h_bitpool_primitive_cat(a, __VA_ARGS__)
#define h_bitpool_primitive_cat(a, ...) a ## __VA_ARGS__

/* Replace an invalid count with 1 so array dimensions remain valid and only the static_assert reports the error. */
#define h_bitpool_valid(count) constexpr_or((count) >= 1 && (count) <= POOR_BITPOOL_MAX_BITS, false)
#define h_bitpool_count(count) _Generic((char (*)[1 + h_bitpool_valid(count)])nullptr, char (*)[2]: (count), default: 1)

/* Bitmap layout:
 * Unused bits are stored as 1 so that counting trailing zeros locates the first unused bit;
 * used bits and padding bits beyond 'count' are stored as 0. Consequently, a zeroed pool
 * appears full, and the bit count is needed only during initialization.
 *
 *  - 1 level  (1..64 bits):        [unused]
 *  - 2 levels (65..4096 bits):     [words][unused...], where bit i of 'words' is 1 iff unused[i] != 0.
 *  - 3 levels (4097..262144 bits): [groups][group...], where each group is a 2-level bitmap of up to
 *                                  4096 bits (the final group may be shorter), and bit g of 'groups'
 *                                  is 1 iff group g has any unused bits. */
constexpr size_t h_bitpool_group_words = 1 + 64;

#define h_bitpool_words(count) (((count) + 63) / 64)
#define h_bitpool_groups(count) h_bitpool_words(h_bitpool_words(count))
#define h_bitpool_level(count) (1 + ((count) > 64) + ((count) > 64 * 64))
#define h_bitpool_total(count) (h_bitpool_words(count) + ((count) > 64) + ((count) > 64 * 64) * h_bitpool_groups(count))

/* poor_bitpool_init() fills the entire bitmap with 1s, then clears the excess high bits (beyond
 * the pool's bits, words, and groups) in the final word of each level. For levels not present at
 * a given pool size, the corresponding mask is UINT64_MAX, making the mask operation on word 0 a no-op. */
#define h_bitpool_low(count) (UINT64_MAX >> (64 - (count)))
#define h_bitpool_last(count) (((count) - 1) % 64 + 1)
#define h_bitpool_last_group_at(count) \
	((size_t)((count) > 64 * 64) * (1 + (h_bitpool_groups(count) - 1) * h_bitpool_group_words))
#define h_bitpool_words_mask(count) ((count) > 64 ? h_bitpool_low(h_bitpool_last(h_bitpool_words(count))) : UINT64_MAX)
#define h_bitpool_groups_mask(count) ((count) > 64 * 64 ? h_bitpool_low(h_bitpool_groups(count)) : UINT64_MAX)

/* h_capacity is never accessed at runtime; its type encodes the bit count. */
#define h_bitpool_declare(name, tag, count, text)								\
	typedef union tag {											\
		uint64_t h_bits[h_bitpool_total(h_bitpool_count(count))];					\
		char (*h_capacity)[h_bitpool_count(count)];							\
		static_assert(h_bitpool_valid(count),								\
			      "bitpool count (" text ") must be an integer constant from 1 to POOR_BITPOOL_MAX_BITS");	\
	} name

#define h_bitpool_capacity(pool) sizeof(*(pool)->h_capacity)
#define h_bitpool_bits(pool) ((pool)->h_bits)

/* Encode the bitmap level as a pointer-to-array type so _Generic dispatches to the matching 1-, 2-, or 3-level helper. */
#define h_bitpool_pick(pool, fn) _Generic((char (*)[h_bitpool_level(h_bitpool_capacity(pool))])nullptr,	\
	char (*)[1]: fn##1, char (*)[2]: fn##2, char (*)[3]: fn##3)

#define h_bitpool_reset(pool) do {										\
	uint64_t *const _tmp_bitpool_bits_ = h_bitpool_bits(pool);						\
	memset(_tmp_bitpool_bits_, 0xff, sizeof((pool)->h_bits));						\
	_tmp_bitpool_bits_[h_bitpool_total(h_bitpool_capacity(pool)) - 1] &=					\
		h_bitpool_low(h_bitpool_last(h_bitpool_capacity(pool)));					\
	_tmp_bitpool_bits_[h_bitpool_last_group_at(h_bitpool_capacity(pool))] &=				\
		h_bitpool_words_mask(h_bitpool_capacity(pool));							\
	_tmp_bitpool_bits_[0] &= h_bitpool_groups_mask(h_bitpool_capacity(pool));				\
} while(0)

#define h_bitpool_init(pool) do {										\
	auto const _tmp_bitpool_ = (pool);									\
	h_bitpool_reset(_tmp_bitpool_);										\
} while(0)

#define h_bitpool_drop_lowest(word) ((word) & ((word) - 1))

static inline size_t h_bitpool_acquire1(uint64_t *bits) {
	const uint64_t left = bits[0];
	if(!left)
		return POOR_BITPOOL_NO_BIT;
	bits[0] = h_bitpool_drop_lowest(left);
	return stdc_trailing_zeros(left);
}

/* Acquires a bit from a 2-level bitmap that has unused bits (precondition: bits[0] != 0).
 * Each word is loaded into a local variable and written back once; updating the bitmap words
 * in place would serialize back-to-back acquisitions so that each waits for the previous one. */
static inline size_t h_bitpool_acquire_in(uint64_t *bits) {
	const uint64_t words = bits[0];
	const size_t word = stdc_trailing_zeros(words);
	const uint64_t left = bits[1 + word];
	const size_t bit = stdc_trailing_zeros(left);
	const uint64_t rest = h_bitpool_drop_lowest(left);
	bits[1 + word] = rest;
	bits[0] = rest ? words : h_bitpool_drop_lowest(words);
	return word * 64 + bit;
}

static inline size_t h_bitpool_acquire2(uint64_t *bits) {
	return bits[0] ? h_bitpool_acquire_in(bits) : POOR_BITPOOL_NO_BIT;
}

static inline size_t h_bitpool_acquire3(uint64_t *bits) {
	const uint64_t groups = bits[0];
	if(!groups)
		return POOR_BITPOOL_NO_BIT;
	const size_t group = stdc_trailing_zeros(groups);
	uint64_t *const words = &bits[1 + group * h_bitpool_group_words];
	const size_t index = h_bitpool_acquire_in(words);
	bits[0] = words[0] ? groups : h_bitpool_drop_lowest(groups);
	return group * 64 * 64 + index;
}

static inline void h_bitpool_release1(uint64_t *bits, size_t index) {
	bits[0] |= UINT64_C(1) << index;
}

static inline void h_bitpool_release2(uint64_t *bits, size_t index) {
	bits[1 + index / 64] |= UINT64_C(1) << (index % 64);
	bits[0] |= UINT64_C(1) << (index / 64);
}

static inline void h_bitpool_release3(uint64_t *bits, size_t index) {
	const size_t group = index / (64 * 64);
	h_bitpool_release2(&bits[1 + group * h_bitpool_group_words], index % (64 * 64));
	bits[0] |= UINT64_C(1) << group;
}

static inline bool h_bitpool_used1(const uint64_t *bits, size_t index) {
	return !(bits[0] >> index & 1);
}

static inline bool h_bitpool_used2(const uint64_t *bits, size_t index) {
	return !(bits[1 + index / 64] >> (index % 64) & 1);
}

static inline bool h_bitpool_used3(const uint64_t *bits, size_t index) {
	return h_bitpool_used2(&bits[1 + index / (64 * 64) * h_bitpool_group_words], index % (64 * 64));
}

static inline size_t h_bitpool_count_unused1(const uint64_t *bits) {
	return stdc_count_ones(bits[0]);
}

/* Scans only from the first to the last word containing unused bits. */
static inline size_t h_bitpool_count_unused2(const uint64_t *bits) {
	const size_t end = stdc_bit_width(bits[0]);
	size_t count = 0;
	for(size_t word = stdc_trailing_zeros(bits[0]); word < end; word++)
		count += stdc_count_ones(bits[1 + word]);
	return count;
}

static inline size_t h_bitpool_count_unused3(const uint64_t *bits) {
	const size_t end = stdc_bit_width(bits[0]);
	size_t count = 0;
	for(size_t group = stdc_trailing_zeros(bits[0]); group < end; group++)
		count += h_bitpool_count_unused2(&bits[1 + group * h_bitpool_group_words]);
	return count;
}

#endif // POOR_BITPOOL_H
