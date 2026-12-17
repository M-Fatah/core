# Sorting

`sort` rearranges the elements of a mutable `View<T>` in place. Pass a whole array or just the range you want to sort.

```cpp
#include <core/sort.h>

I32 values[] = {7, 2, 8, 2};
sort(view_from(values)); // 2, 2, 7, 8

sort(view_from(values + 1, 3), [](I32 a, I32 b) { return a > b; }); // 2, 8, 7, 2
```

The default order uses `<`. A custom predicate returns true when its first argument belongs before its second. It must define a strict weak ordering.

The implementation uses heapsort. It takes O(n log n) time and constant extra space. Equal elements may change order.