#include <poor_bitpool.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

constexpr size_t SMALL_BITS = 50;
constexpr size_t WIDE_BITS = 1000;
constexpr size_t DEEP_BITS = 5000;
enum { EDGE_BITS = 4160 };

poor_bitpool_declare(small_pool, SMALL_BITS);
poor_bitpool_declare(word_pool, 64);
poor_bitpool_declare(wide_pool, WIDE_BITS);
poor_bitpool_declare(full_pool, 64 * 64);
poor_bitpool_declare(deep_pool, DEEP_BITS);
poor_bitpool_declare(edge_pool, EDGE_BITS);
poor_bitpool_declare(max_pool, POOR_BITPOOL_MAX_BITS);

static_assert(sizeof(small_pool) == 8 && sizeof(word_pool) == 8 && alignof(small_pool) == alignof(uint64_t));
static_assert(sizeof(wide_pool) == 8 * (1 + 16) && sizeof(full_pool) == 8 * (1 + 64));
static_assert(sizeof(deep_pool) == 8 * (1 + 2 + 79) && sizeof(edge_pool) == 8 * (1 + 2 + 65));
static_assert(sizeof(max_pool) == 8 * (1 + 64 + 4096) && alignof(max_pool) == alignof(uint64_t));
static_assert(POOR_BITPOOL_MAX_BITS == 262144 && POOR_BITPOOL_NO_BIT == SIZE_MAX);
static_assert(_Generic(POOR_BITPOOL_NO_BIT, size_t: 1, default: 0));

static bool is_zeroed(const void *addr, size_t bytes) {
	const unsigned char *byte = addr;
	for(size_t i = 0; i < bytes; i++)
		if(byte[i])
			return false;
	return true;
}

static bool has_bit(const uint64_t *words, size_t bit) {
	return words[bit / 64] >> (bit % 64) & 1;
}

/* A two-level bitmap is laid out as [words][unused...], where bit w of 'words' is set iff unused[w] != 0. */
static bool is_consistent2(const uint64_t *bits, size_t count) {
	const size_t words = (count + 63) / 64;

	for(size_t word = 0; word < 64; word++)
		if(has_bit(bits, word) != (word < words && bits[1 + word] != 0))
			return false;
	for(size_t i = count; i < words * 64; i++)
		if(has_bit(bits + 1, i))
			return false;
	return true;
}

/* A bitmap is [unused], a two-level bitmap, or [groups][group...] where each group holds up to 4096 bits. */
static bool is_consistent(const uint64_t *bits, size_t count) {
	if(count <= 64)
		return count == 64 || !(bits[0] >> count);
	if(count <= 64 * 64)
		return is_consistent2(bits, count);

	const size_t groups = (count + 4095) / 4096;
	for(size_t group = 0; group < 64; group++) {
		if(group >= groups) {
			if(has_bit(bits, group))
				return false;
			continue;
		}
		const uint64_t *words = &bits[1 + group * 65];
		if(!is_consistent2(words, group + 1 < groups ? 4096 : count - group * 4096))
			return false;
		if(has_bit(bits, group) != (words[0] != 0))
			return false;
	}
	return true;
}

#define consistent(pool) is_consistent((pool)->h_bits, poor_bitpool_capacity(pool))

#define is_full(pool) (poor_bitpool_acquire(pool) == POOR_BITPOOL_NO_BIT && consistent(pool)			\
	&& poor_bitpool_used_count(pool) == poor_bitpool_capacity(pool))

#define is_zeroed_full(pool) (is_zeroed(pool, sizeof(*(pool))) && poor_bitpool_is_used(pool, 0)			\
	&& poor_bitpool_is_used(pool, poor_bitpool_capacity(pool) - 1)						\
	&& poor_bitpool_used_count(pool) == poor_bitpool_capacity(pool))

#define fill(pool) do {												\
	for(size_t i = 0; i < poor_bitpool_capacity(pool); i++) {						\
		assert(!poor_bitpool_is_used(pool, i) && poor_bitpool_acquire(pool) == i);			\
		assert(poor_bitpool_is_used(pool, i) && poor_bitpool_used_count(pool) == i + 1);		\
	}													\
	assert(is_full(pool));											\
} while(0)

/* Releases all bits in reverse order. 'fresh' is a snapshot of the bitmap taken right after initialization. */
#define drain(pool, fresh) do {											\
	for(size_t i = poor_bitpool_capacity(pool); i-- > 0;) {							\
		poor_bitpool_release(pool, i);									\
		assert(!poor_bitpool_is_used(pool, i));								\
	}													\
	assert(poor_bitpool_used_count(pool) == 0 && consistent(pool));						\
	assert(!memcmp(pool, fresh, sizeof(*(fresh))));								\
} while(0)

/* Releases the listed bits in reverse order and verifies they are acquired again in ascending order. */
#define refill(pool, ...) do {											\
	const size_t indexes[] = {__VA_ARGS__};									\
	const size_t n = sizeof(indexes) / sizeof(indexes[0]);							\
	for(size_t i = n; i-- > 0;) {										\
		poor_bitpool_release(pool, indexes[i]);								\
		assert(!poor_bitpool_is_used(pool, indexes[i]) && consistent(pool));				\
	}													\
	assert(poor_bitpool_used_count(pool) == poor_bitpool_capacity(pool) - n);				\
	for(size_t i = 0; i < n; i++)										\
		assert(poor_bitpool_acquire(pool) == indexes[i] && consistent(pool));				\
	assert(is_full(pool));											\
} while(0)

#define level_test(count, words) {										\
	poor_bitpool_declare(counted, count);									\
	static counted pool;											\
	static_assert(sizeof(pool) == 8 * (words) && poor_bitpool_capacity(&pool) == (count));			\
	assert(is_zeroed_full(&pool) && is_full(&pool));							\
	poor_bitpool_init(&pool);										\
	const counted fresh = pool;										\
	assert(poor_bitpool_used_count(&pool) == 0 && consistent(&pool));					\
	fill(&pool);												\
	refill(&pool, 0);											\
	refill(&pool, (count) / 2);										\
	refill(&pool, (count) - 1);										\
	drain(&pool, &fresh);											\
	fill(&pool);												\
	poor_bitpool_init(&pool);										\
	assert(!memcmp(&pool, &fresh, sizeof(fresh)) && poor_bitpool_acquire(&pool) == 0);			\
	assert(poor_bitpool_acquire(&pool) == ((count) > 1 ? 1 : POOR_BITPOOL_NO_BIT));				\
}

static int bitpool_level_test(void) {
	level_test(1, 1)
	level_test(2, 1)
	level_test(63, 1)
	level_test(64, 1)
	level_test(65, 1 + 2)
	level_test(127, 1 + 2)
	level_test(128, 1 + 2)
	level_test(129, 1 + 3)
	level_test(4095, 1 + 64)
	level_test(4096, 1 + 64)
	level_test(4097, 1 + 2 + 65)
	level_test(8191, 1 + 2 + 128)
	level_test(8192, 1 + 2 + 128)
	level_test(8193, 1 + 3 + 129)
	return 0;
}

/* A zeroed pool has no unused bits: releasing some of them gives the same bitmap as acquiring all and releasing those. */
#define zeroed_test(pool_type) {										\
	static pool_type pool;											\
	pool_type local = {}, fresh;										\
														\
	assert(is_zeroed_full(&pool) && is_full(&pool) && is_zeroed_full(&local) && is_full(&local));		\
	assert(is_zeroed(&pool, sizeof(pool)) && is_zeroed(&local, sizeof(local)));				\
														\
	poor_bitpool_init(&fresh);										\
	for(size_t i = 0; i < poor_bitpool_capacity(&fresh); i++)						\
		assert(poor_bitpool_acquire(&fresh) == i);							\
	for(size_t i = 0; i < poor_bitpool_capacity(&fresh); i += 3)						\
		poor_bitpool_release(&fresh, i);								\
	for(size_t i = poor_bitpool_capacity(&pool); i-- > 0;)							\
		if(i % 3 == 0)											\
			poor_bitpool_release(&pool, i);								\
	assert(!memcmp(&pool, &fresh, sizeof(fresh)) && consistent(&pool));					\
	assert(poor_bitpool_acquire(&pool) == 0 && poor_bitpool_acquire(&pool) == 3);				\
														\
	poor_bitpool_init(&local);										\
	assert(poor_bitpool_acquire(&local) == 0 && poor_bitpool_used_count(&local) == 1);			\
	memset(&local, 0, sizeof(local));									\
	assert(is_zeroed_full(&local) && is_full(&local));							\
}

static int bitpool_zeroed_test(void) {
	zeroed_test(small_pool)
	zeroed_test(wide_pool)
	zeroed_test(deep_pool)
	return 0;
}

static int bitpool_small_test(void) {
	small_pool pool;
	const small_pool *const_pool = &pool;

	static_assert(poor_bitpool_capacity(&pool) == SMALL_BITS && poor_bitpool_capacity(const_pool) == SMALL_BITS);
	static_assert(_Generic(poor_bitpool_capacity(&pool), size_t: 1, default: 0));
	static_assert(_Generic(poor_bitpool_is_used(&pool, 0), bool: 1, default: 0));
	static_assert(_Generic(poor_bitpool_used_count(&pool), size_t: 1, default: 0));
	static_assert(_Generic(poor_bitpool_acquire(&pool), size_t: 1, default: 0));
	static_assert(_Generic((typeof(poor_bitpool_release(&pool, 0)) *)nullptr, void *: 1, default: 0));

	memset(&pool, 0x5a, sizeof(pool));
	poor_bitpool_init(&pool);
	const small_pool fresh = pool;
	assert(poor_bitpool_used_count(&pool) == 0 && !poor_bitpool_is_used(&pool, 0) && consistent(&pool));
	assert(pool.h_bits[0] == (UINT64_C(1) << SMALL_BITS) - 1);
	fill(&pool);
	assert(pool.h_bits[0] == 0);
	assert(poor_bitpool_used_count(const_pool) == SMALL_BITS && poor_bitpool_is_used(const_pool, SMALL_BITS - 1));
	refill(&pool, 3, 30, 49);
	drain(&pool, &fresh);
	return 0;
}

static int bitpool_word_test(void) {
	word_pool pool;

	poor_bitpool_init(&pool);
	const word_pool fresh = pool;
	assert(pool.h_bits[0] == UINT64_MAX);
	fill(&pool);
	assert(pool.h_bits[0] == 0);
	refill(&pool, 63);
	refill(&pool, 0, 1, 62, 63);
	drain(&pool, &fresh);
	return 0;
}

static int bitpool_wide_test(void) {
	static wide_pool pool;

	poor_bitpool_init(&pool);
	const wide_pool fresh = pool;
	assert(pool.h_bits[0] == (UINT64_C(1) << 16) - 1 && pool.h_bits[1] == UINT64_MAX);
	assert(pool.h_bits[16] == (UINT64_C(1) << 40) - 1);
	fill(&pool);
	assert(pool.h_bits[0] == 0);
	refill(&pool, 0, 3, 64, 999);
	refill(&pool, 959, 960, 999);
	refill(&pool, 63, 64, 127, 128);
	drain(&pool, &fresh);
	return 0;
}

static int bitpool_full_test(void) {
	static full_pool pool;

	poor_bitpool_init(&pool);
	const full_pool fresh = pool;
	assert(pool.h_bits[0] == UINT64_MAX && pool.h_bits[64] == UINT64_MAX);
	fill(&pool);
	assert(pool.h_bits[0] == 0);
	refill(&pool, 4095);
	refill(&pool, 0, 4031, 4032, 4095);
	drain(&pool, &fresh);
	return 0;
}

static int bitpool_deep_test(void) {
	static deep_pool pool;

	poor_bitpool_init(&pool);
	const deep_pool fresh = pool;
	assert(pool.h_bits[0] == 3 && pool.h_bits[1] == UINT64_MAX && pool.h_bits[1 + 65] == (UINT64_C(1) << 15) - 1);
	assert(pool.h_bits[1 + 2 + 79 - 1] == 0xff);
	fill(&pool);
	assert(pool.h_bits[0] == 0 && pool.h_bits[1] == 0 && pool.h_bits[1 + 65] == 0);
	refill(&pool, 0, 64, 4095, 4096, 4160, 4999);
	refill(&pool, 4991, 4992, 4999);
	drain(&pool, &fresh);
	return 0;
}

static int bitpool_edge_test(void) {
	static edge_pool pool;

	poor_bitpool_init(&pool);
	const edge_pool fresh = pool;
	assert(pool.h_bits[0] == 3 && pool.h_bits[1] == UINT64_MAX && pool.h_bits[1 + 65] == 1);
	assert(pool.h_bits[1 + 65 + 1] == UINT64_MAX);
	fill(&pool);
	refill(&pool, 4159);
	refill(&pool, 4095, 4096, 4159);
	drain(&pool, &fresh);
	return 0;
}

static int bitpool_max_test(void) {
	static max_pool pool, fresh;

	poor_bitpool_init(&pool);
	fresh = pool;
	assert(pool.h_bits[0] == UINT64_MAX && pool.h_bits[1 + 63 * 65] == UINT64_MAX);
	assert(pool.h_bits[1 + 64 + 4096 - 1] == UINT64_MAX);
	/* Counting scans the bitmap, so the count is checked only at the first and last bit of each word. */
	for(size_t i = 0; i < POOR_BITPOOL_MAX_BITS; i++) {
		assert(!poor_bitpool_is_used(&pool, i) && poor_bitpool_acquire(&pool) == i);
		assert(poor_bitpool_is_used(&pool, i));
		if(i % 64 == 0 || i % 64 == 63)
			assert(poor_bitpool_used_count(&pool) == i + 1);
	}
	assert(is_full(&pool));
	assert(pool.h_bits[0] == 0);
	refill(&pool, POOR_BITPOOL_MAX_BITS - 1);
	refill(&pool, 0, 4095, 4096, 258047, 258048, POOR_BITPOOL_MAX_BITS - 1);
	drain(&pool, &fresh);
	return 0;
}

static uint64_t rng_next(uint64_t *state) {
	uint64_t x = *state;
	x ^= x << 13;
	x ^= x >> 7;
	x ^= x << 17;
	return *state = x;
}

/* Compares the pool with a model of it: an array of flags, where the first unused bit is searched for. */
#define random_test(pool_type, capacity, ops) {									\
	static pool_type pool;											\
	static bool used[capacity];										\
	static size_t live[capacity];										\
	size_t live_count = 0;											\
	uint64_t state = 0x9e3779b97f4a7c15;									\
														\
	poor_bitpool_init(&pool);										\
	for(unsigned op = 0; op < (ops); op++) {								\
		const uint64_t roll = rng_next(&state);								\
		const bool filling = op / ((ops) / 4) % 2 == 0;							\
		const bool want_acquire = roll & 3 ? filling : !filling;					\
														\
		if(live_count == (capacity))									\
			assert(poor_bitpool_acquire(&pool) == POOR_BITPOOL_NO_BIT);				\
		if(!live_count || (want_acquire && live_count < (capacity))) {					\
			size_t lowest = 0;									\
			while(used[lowest])									\
				lowest++;									\
			assert(!poor_bitpool_is_used(&pool, lowest) && poor_bitpool_acquire(&pool) == lowest);	\
			assert(poor_bitpool_is_used(&pool, lowest));						\
			used[lowest] = true;									\
			live[live_count++] = lowest;								\
		} else {											\
			const size_t pick = (size_t)((roll >> 2) % live_count);					\
			const size_t index = live[pick];							\
			assert(poor_bitpool_is_used(&pool, index));						\
			poor_bitpool_release(&pool, index);							\
			assert(!poor_bitpool_is_used(&pool, index));						\
			used[index] = false;									\
			live[pick] = live[--live_count];							\
		}												\
		assert(poor_bitpool_used_count(&pool) == live_count && consistent(&pool));			\
		if(op % 512 == 0)										\
			for(size_t i = 0; i < (capacity); i++)							\
				assert(poor_bitpool_is_used(&pool, i) == used[i]);				\
	}													\
}

static int bitpool_random_small_test(void) {
	random_test(small_pool, SMALL_BITS, 20000)
	return 0;
}

static int bitpool_random_wide_test(void) {
	random_test(wide_pool, WIDE_BITS, 40000)
	return 0;
}

static int bitpool_random_deep_test(void) {
	random_test(deep_pool, DEEP_BITS, 60000)
	return 0;
}

struct block {
	uint64_t id;
	uint64_t payload[3];
};

static int bitpool_index_test(void) {
	static struct block blocks[SMALL_BITS];
	static char names[SMALL_BITS][8];
	small_pool pool;

	poor_bitpool_init(&pool);
	for(size_t i = 0; i < SMALL_BITS; i++) {
		struct block *block = &blocks[poor_bitpool_acquire(&pool)];
		assert(block == &blocks[i]);
		block->id = i;
		snprintf(names[i], sizeof(names[i]), "%zu", i);
	}

	const size_t none = poor_bitpool_acquire(&pool);
	assert(none == POOR_BITPOOL_NO_BIT && none >= poor_bitpool_capacity(&pool));

	poor_bitpool_release(&pool, (size_t)(&blocks[30] - blocks));
	poor_bitpool_release(&pool, 3);
	const size_t first = poor_bitpool_acquire(&pool), second = poor_bitpool_acquire(&pool);
	assert(first == 3 && second == 30 && blocks[second].id == 30 && !strcmp(names[second], "30"));
	assert(poor_bitpool_acquire(&pool) == POOR_BITPOOL_NO_BIT);
	return 0;
}

static int bitpool_const_test(void) {
	wide_pool pool;
	const wide_pool *const_pool = &pool;
	poor_bitpool_init(&pool);
	for(size_t i = 0; i < 70; i++)
		assert(poor_bitpool_acquire(&pool) == i);
	poor_bitpool_release(&pool, 65);

	static_assert(_Generic(poor_bitpool_is_used(const_pool, 0), bool: 1, default: 0));
	static_assert(_Generic(poor_bitpool_used_count(const_pool), size_t: 1, default: 0));
	static_assert(poor_bitpool_capacity(const_pool) == WIDE_BITS);

	assert(poor_bitpool_is_used(const_pool, 64) && !poor_bitpool_is_used(const_pool, 65));
	assert(poor_bitpool_is_used(const_pool, 69) && !poor_bitpool_is_used(const_pool, 70));
	assert(poor_bitpool_used_count(const_pool) == 69);

	const wide_pool snapshot = pool;
	assert(poor_bitpool_used_count(&snapshot) == 69 && !poor_bitpool_is_used(&snapshot, 65));
	return 0;
}

/* A pool is plain data: a copy of it continues on its own. */
#define copy_test(pool_type) {											\
	static pool_type pool, copy, bytes;									\
	poor_bitpool_init(&pool);										\
	for(size_t i = 0; i < poor_bitpool_capacity(&pool) / 2; i++)						\
		assert(poor_bitpool_acquire(&pool) == i);							\
	poor_bitpool_release(&pool, 7);										\
														\
	copy = pool;												\
	memcpy(&bytes, &pool, sizeof(pool));									\
	assert(poor_bitpool_acquire(&copy) == 7 && poor_bitpool_acquire(&bytes) == 7);				\
	assert(poor_bitpool_acquire(&copy) == poor_bitpool_capacity(&pool) / 2);				\
	poor_bitpool_release(&bytes, 0);									\
	assert(!poor_bitpool_is_used(&pool, 7) && poor_bitpool_is_used(&pool, 0));				\
	assert(poor_bitpool_used_count(&pool) == poor_bitpool_capacity(&pool) / 2 - 1);			\
	assert(poor_bitpool_used_count(&copy) == poor_bitpool_capacity(&pool) / 2 + 1);			\
	assert(poor_bitpool_used_count(&bytes) == poor_bitpool_capacity(&pool) / 2 - 1);			\
	assert(consistent(&pool) && consistent(&copy) && consistent(&bytes));					\
	assert(poor_bitpool_acquire(&pool) == 7 && poor_bitpool_acquire(&bytes) == 0);				\
}

static int bitpool_copy_test(void) {
	copy_test(small_pool)
	copy_test(wide_pool)
	copy_test(deep_pool)
	return 0;
}

struct owner {
	char tag;
	wide_pool pool;
	char tail;
};

static volatile size_t picked = 1;

/* A pool works the same wherever it lives. */
static int bitpool_place_test(void) {
	static struct owner owners[3];
	struct owner local[3] = {}, *heap = malloc(3 * sizeof(*heap));
	wide_pool *alone = malloc(sizeof(*alone));
	assert(heap && alone);
	memset(heap, 0xa5, 3 * sizeof(*heap));
	memset(alone, 0xa5, sizeof(*alone));

	wide_pool *pools[] = {&owners[picked].pool, &local[picked].pool, &heap[picked].pool, alone};
	for(size_t i = 0; i < sizeof(pools) / sizeof(pools[0]); i++) {
		poor_bitpool_init(pools[i]);
		for(size_t index = 0; index <= 64 + i; index++)
			assert(poor_bitpool_acquire(pools[i]) == index);
		poor_bitpool_release(pools[i], i);
	}
	for(size_t i = 0; i < sizeof(pools) / sizeof(pools[0]); i++) {
		assert(poor_bitpool_used_count(pools[i]) == 64 + i && consistent(pools[i]));
		assert(poor_bitpool_acquire(pools[i]) == i && poor_bitpool_acquire(pools[i]) == 65 + i);
	}

	assert(is_zeroed(&owners[0], sizeof(owners[0])) && is_zeroed(&owners[2], sizeof(owners[2])));
	assert(is_zeroed(&local[0], sizeof(local[0])) && is_zeroed(&local[2], sizeof(local[2])));
	assert(!owners[1].tag && !owners[1].tail && !local[1].tag && !local[1].tail);
	assert((unsigned char)heap[1].tag == 0xa5 && (unsigned char)heap[1].tail == 0xa5);
	free(heap);
	free(alone);
	return 0;
}

static int bitpool_expression_test(void) {
	small_pool pool;
	size_t count = 0;

	poor_bitpool_init(&pool);
	auto first = poor_bitpool_acquire(&pool);
	static_assert(_Generic(first, size_t: 1, default: 0));
	assert(first == 0);

	for(size_t i = poor_bitpool_acquire(&pool); i != POOR_BITPOOL_NO_BIT; i = poor_bitpool_acquire(&pool))
		count++;
	assert(count == SMALL_BITS - 1 && poor_bitpool_used_count(&pool) == SMALL_BITS);

	for(size_t i = 0; i < SMALL_BITS; poor_bitpool_release(&pool, i), i += 2)
		assert(poor_bitpool_is_used(&pool, i));
	assert(poor_bitpool_used_count(&pool) == SMALL_BITS / 2);

	const bool odd = picked;
	odd ? poor_bitpool_release(&pool, 1) : poor_bitpool_release(&pool, 3);
	auto lowest = (poor_bitpool_release(&pool, 5), poor_bitpool_acquire(&pool));
	assert(lowest == 0);
	assert(!poor_bitpool_is_used(&pool, 1) && poor_bitpool_is_used(&pool, 3) && !poor_bitpool_is_used(&pool, 5));

	if(poor_bitpool_acquire(&pool) != 1)
		return 1;
	return poor_bitpool_acquire(&pool) == 2 ? 0 : 1;
}

static int evals[3];
#define arg(i, x) (evals[i]++, (x))
#define once(...) do {											\
	memset(evals, 0, sizeof(evals));								\
	__VA_ARGS__;											\
	assert(evals[0] == 1 && evals[1] <= 1 && evals[2] <= 1);					\
} while(0)

#define single_eval_test(pool_type) {										\
	pool_type pools[2] = {};										\
	size_t index;												\
														\
	int i = 0;												\
	poor_bitpool_init(&pools[i++]);										\
	assert(i == 1 && !poor_bitpool_used_count(&pools[0]) && is_zeroed_full(&pools[1]));			\
	index = poor_bitpool_acquire(&pools[--i]);								\
	assert(i == 0 && index == 0 && poor_bitpool_is_used(&pools[i++], 0) && i == 1);				\
	assert(poor_bitpool_used_count(&pools[--i]) == 1 && i == 0);						\
	poor_bitpool_release(&pools[i++], index);								\
	assert(i == 1 && poor_bitpool_used_count(&pools[0]) == 0 && is_zeroed_full(&pools[1]));		\
														\
	once(poor_bitpool_init(arg(0, &pools[1])));								\
	once(index = poor_bitpool_acquire(arg(0, &pools[1])));							\
	assert(index == 0);											\
	once(assert(poor_bitpool_is_used(arg(0, &pools[1]), arg(1, 0))));					\
	once(assert(poor_bitpool_used_count(arg(0, &pools[1])) == 1));						\
	once(poor_bitpool_release(arg(0, &pools[1]), arg(1, index)));						\
	assert(poor_bitpool_used_count(&pools[1]) == 0);							\
														\
	memset(evals, 0, sizeof(evals));									\
	static_assert(poor_bitpool_capacity(arg(0, &pools[0])) == sizeof(*pools[0].h_capacity));		\
	assert(!evals[0]);											\
}

static int bitpool_single_eval_test(void) {
	single_eval_test(small_pool)
	single_eval_test(wide_pool)
	single_eval_test(deep_pool)
	return 0;
}

static int bitpool_shadow_test(void) {
	poor_bitpool_declare(shadow_pool, 2);
	shadow_pool outer;
	poor_bitpool_init(&outer);
	assert(poor_bitpool_acquire(&outer) == 0);

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wshadow"
	{
		poor_bitpool_declare(shadow_pool, 70);
		shadow_pool inner;
		static_assert(poor_bitpool_capacity(&inner) == 70 && poor_bitpool_capacity(&outer) == 2);
		static_assert(sizeof(inner) == 8 * (1 + 2) && sizeof(outer) == 8);
		poor_bitpool_init(&inner);
		for(size_t i = 0; i < 70; i++)
			assert(poor_bitpool_acquire(&inner) == i);
		assert(poor_bitpool_acquire(&inner) == POOR_BITPOOL_NO_BIT && poor_bitpool_acquire(&outer) == 1);
	}
#pragma GCC diagnostic pop

	assert(poor_bitpool_acquire(&outer) == POOR_BITPOOL_NO_BIT && poor_bitpool_used_count(&outer) == 2);
	return 0;
}

typedef int test_fn (void);

#define TEST_FN(fn) {#fn, fn}
static struct tests_struct {
	const char *test_name;
	test_fn *fn;
} tests[] = {
	TEST_FN(bitpool_level_test),
	TEST_FN(bitpool_zeroed_test),
	TEST_FN(bitpool_small_test),
	TEST_FN(bitpool_word_test),
	TEST_FN(bitpool_wide_test),
	TEST_FN(bitpool_full_test),
	TEST_FN(bitpool_deep_test),
	TEST_FN(bitpool_edge_test),
	TEST_FN(bitpool_max_test),
	TEST_FN(bitpool_random_small_test),
	TEST_FN(bitpool_random_wide_test),
	TEST_FN(bitpool_random_deep_test),
	TEST_FN(bitpool_index_test),
	TEST_FN(bitpool_const_test),
	TEST_FN(bitpool_copy_test),
	TEST_FN(bitpool_place_test),
	TEST_FN(bitpool_expression_test),
	TEST_FN(bitpool_single_eval_test),
	TEST_FN(bitpool_shadow_test),
};

int main(int argc, char **argv) {
	if(argc != 2)
		return fprintf(stderr, "usage: %s test_name\n", argv[0]), 1;

	for(size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); i++)
		if(!strcmp(argv[1], tests[i].test_name))
			return tests[i].fn();

	return fprintf(stderr, "No test found with name: \"%s\"\n", argv[1]), 1;
}
