#pragma once

#include "core/containers/view.h"

template <typename T, typename P>
requires (!is_same_v<T, const T>)
inline static void
sort(View<T> values, P &&predicate)
{
	//
	// Build a heap in place. The root holds the element that belongs
	// last, so each pass can put it directly into its final position.
	//
	constexpr auto sift_down = [](View<T> values, U64 root, U64 count, P &predicate) {
		T value = values[root];
		while (root < count / 2)
		{
			U64 child = 2 * root + 1;
			if (child + 1 < count && predicate(values[child], values[child + 1]))
				++child;

			if (!predicate(value, values[child]))
				break;

			values[root] = values[child];
			root = child;
		}

		values[root] = value;
	};

	for (U64 i = values.count / 2; i > 0; --i)
		sift_down(values, i - 1, values.count, predicate);

	for (U64 count = values.count; count > 1; --count)
	{
		T last = values[count - 1];
		values[count - 1] = values[0];
		values[0] = last;
		sift_down(values, 0, count - 1, predicate);
	}
}

template <typename T>
requires (!is_same_v<T, const T>)
inline static void
sort(View<T> values)
{
	sort(values, [](const T &a, const T &b) { return a < b; });
}