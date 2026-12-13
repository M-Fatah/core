#include <core/tester.h>
#include <core/defer.h>
#include <core/containers/array.h>
#include <core/containers/hash_set.h>
#include <core/containers/hash_table.h>
#include <core/containers/ring_buffer.h>
#include <core/containers/view.h>
#include <core/containers/stack_array.h>
#include <core/containers/string.h>
#include <core/containers/string_interner.h>

TESTER_TEST("[CONTAINERS]: Array")
{
	// ("init")
	{
		{
			auto array = array_init<I32>();
			DEFER(array_deinit(array));

			TESTER_CHECK(array.data == nullptr);
			TESTER_CHECK(array.count == 0);
			TESTER_CHECK(array.capacity == 0);
			TESTER_CHECK(array.allocator != nullptr);
		}

		{
			auto array = array_init_with_capacity<I32>(100);
			DEFER(array_deinit(array));

			TESTER_CHECK(array.data != nullptr);
			TESTER_CHECK(array.count == 0);
			TESTER_CHECK(array.capacity == 100);
			TESTER_CHECK(array.allocator != nullptr);
		}

		{
			auto array = array_init_with_count<I32>(100);
			DEFER(array_deinit(array));

			TESTER_CHECK(array.data != nullptr);
			TESTER_CHECK(array.count == 100);
			TESTER_CHECK(array.capacity == 100);
			TESTER_CHECK(array.allocator != nullptr);
		}

		{
			auto array = array_init_from({1, 2, 3, 4, 5});
			DEFER(array_deinit(array));

			TESTER_CHECK(array.data != nullptr);
			TESTER_CHECK(array.count == 5);
			TESTER_CHECK(array.capacity == 5);
			TESTER_CHECK(array.allocator != nullptr);
			TESTER_CHECK(array[0] == 1);
			TESTER_CHECK(array[1] == 2);
			TESTER_CHECK(array[2] == 3);
			TESTER_CHECK(array[3] == 4);
			TESTER_CHECK(array[4] == 5);
		}
	}

	// ("copy")
	{
		auto array1 = array_init_from({1, 2, 3});
		DEFER(array_deinit(array1));

		auto array2 = array_copy(array1);
		DEFER(array_deinit(array2));

		TESTER_CHECK(array2.count == array1.count);
		TESTER_CHECK(array2.capacity == array1.capacity);
		for (U64 i = 0; i < array2.count; ++i)
			TESTER_CHECK(array2[i] == array1[i]);
	}

	// ("from view")
	{
		I32 values[] = {1, 2, 3};
		auto array = array_from(view_from(values));
		DEFER(array_deinit(array));

		TESTER_CHECK(array.count == count_of(values));
		TESTER_CHECK(array.capacity == count_of(values));
		TESTER_CHECK(array.allocator == memory::heap_allocator());
		TESTER_CHECK(array.data != values);
		for (U64 i = 0; i < array.count; ++i)
			TESTER_CHECK(array[i] == values[i]);
		array[0] = 10;
		TESTER_CHECK(values[0] == 1);
	}

	// ("from const view")
	{
		const I32 values[] = {1, 2, 3};
		auto array = array_from(view_from(values));
		DEFER(array_deinit(array));

		TESTER_CHECK(array.count == count_of(values));
		for (U64 i = 0; i < array.count; ++i)
			TESTER_CHECK(array[i] == values[i]);
		array[0] = 10;
		TESTER_CHECK(values[0] == 1);
	}

	// ("from pointer view")
	{
		memory::Arena_Allocator_Mark mark = memory::temp_allocator_mark();
		DEFER(memory::temp_allocator_reset_to_mark(mark));

		const I32 values[] = {1, 2};
		const I32 *const pointers[] = {&values[0], &values[1]};
		Array<const I32 *> array = array_from(view_from(pointers), memory::temp_allocator());
		DEFER(array_deinit(array));

		TESTER_CHECK(array.count == count_of(pointers));
		TESTER_CHECK(array.allocator == memory::temp_allocator());
		TESTER_CHECK(array.data != pointers);
		for (U64 i = 0; i < array.count; ++i)
			TESTER_CHECK(array[i] == pointers[i]);
		array[0] = &values[1];
		TESTER_CHECK(pointers[0] == &values[0]);
	}

	// ("from string view")
	{
		const char bytes[] = {'a', '\0', 'b'};
		String_View text = {bytes, count_of(bytes)};
		Array<char> array = array_from(text);
		DEFER(array_deinit(array));

		TESTER_CHECK(array.count == count_of(bytes));
		TESTER_CHECK(array.capacity == count_of(bytes));
		TESTER_CHECK(array.data != bytes);
		TESTER_CHECK(array[0] == 'a' && array[1] == '\0' && array[2] == 'b');
		array[0] = 'c';
		TESTER_CHECK(bytes[0] == 'a');
	}

	// ("from empty view")
	{
		auto array = array_from(View<const I32>());
		DEFER(array_deinit(array));

		TESTER_CHECK(array.count == 0);
		TESTER_CHECK(array.capacity == 0);
	}

	// ("fill")
	{
		auto array = array_init_with_count<F32>(50);
		DEFER(array_deinit(array));

		array_fill(array, 5.0f);
		for (U64 i = 0; i < array.count; ++i)
			TESTER_CHECK(array[i] == 5.0f);
	}

	// ("reserve")
	{
		auto array = array_init_with_capacity<I32>(10);
		DEFER(array_deinit(array));

		TESTER_CHECK(array.data != nullptr);
		TESTER_CHECK(array.capacity == 10);
		I32 *data = array.data;
		array_reserve(array, 10);
		TESTER_CHECK(array.data == data);
		TESTER_CHECK(array.capacity == 10);

		array_reserve(array, 20);
		TESTER_CHECK(array.data != nullptr);
		TESTER_CHECK(array.capacity == 30);
	}

	{
		Array<I32> array = array_init<I32>();
		DEFER(array_deinit(array));

		array_reserve(array, 1);
		I32 *data = array.data;
		array_push(array, 42);
		TESTER_CHECK(array.data == data);
		TESTER_CHECK(array.capacity == 1);
		TESTER_CHECK(array.count == 1 && array[0] == 42);

		array_push(array, 43);
		TESTER_CHECK(array.count == 2 && array[0] == 42 && array[1] == 43);
	}

	// ("push/pop/last")
	{
		auto array = array_init<U64>();
		DEFER(array_deinit(array));

		for (U64 i = 0; i < 100; ++i)
			array_push(array, i);
		TESTER_CHECK(array.count == 100);

		for (U64 i = 0; i < array.count; ++i)
			TESTER_CHECK(array[i] == i);

		TESTER_CHECK(array_back(array) == 99);

		for (U64 i = 0; i < 100; ++i)
			TESTER_CHECK(array_pop(array) == 99 - i);

		TESTER_CHECK(array.count == 0);
	}

	// ("remove")
	{
		auto array = array_init<U64>();
		DEFER(array_deinit(array));

		for (U64 i = 0; i < 100; ++i)
			array_push(array, i);
		TESTER_CHECK(array.count == 100);

		array_remove(array, array.count - 1);
		TESTER_CHECK(array.count == 99);
		for (U64 i = 0; i < 99; ++i)
			TESTER_CHECK(array[i] == i);

		array_remove(array, 0);
		TESTER_CHECK(array[0] == 98);
		TESTER_CHECK(array.count == 98);

		array_remove_ordered(array, 0);
		for (U64 i = 0; i < 97; ++i)
			TESTER_CHECK(array[i] == i + 1);
		TESTER_CHECK(array.count == 97);
		array_remove(array, 0);

		array_remove_if(array, [](U64 element) {
			return element % 2 == 0;
		});
		TESTER_CHECK(array.count == 48);
	}

	// ("remove_ordered")
	{
		auto array = array_init<I32>();
		DEFER(array_deinit(array));

		for (U64 i = 0; i < 100; ++i)
			array_push(array, I32(i));
		TESTER_CHECK(array.count == 100);

		array_remove_ordered_if(array, [](I32 element) {
			return element % 2 == 0;
		});

		I32 j = 1;
		for (U64 i = 0; i < 50; ++i)
		{
			TESTER_CHECK(array[i] == j);
			j += 2;
		}
		TESTER_CHECK(array.count == 50);

		array_remove_ordered(array, 0);
		j = 3;
		for (U64 i = 0; i < 49; ++i)
		{
			TESTER_CHECK(array[i] == j);
			j += 2;
		}
		TESTER_CHECK(array.count == 49);
	}

	// ("append")
	{
		auto array1 = array_init_from({0, 1, 2, 3, 4});
		DEFER(array_deinit(array1));

		auto array2 = array_init_from({5, 6, 7, 8, 9});
		DEFER(array_deinit(array2));

		array_append(array1, array2);
		TESTER_CHECK(array1.count == 10);

		for (I32 i = 0; i < (I32)array1.count; ++i)
			TESTER_CHECK(array1[i] == i);
	}

	// ("iterators")
	{
		auto array = array_init_from<I32>({0, 1, 2, 3, 4});
		DEFER(array_deinit(array));

		TESTER_CHECK(begin(array) == array.data);
		TESTER_CHECK(end(array) == array.data + array.count);

		I32 i = 0;
		for (auto v : array)
			TESTER_CHECK(v == i++);

		i = 0;
		for (const auto v: array)
			TESTER_CHECK(v == i++);

		for (auto &v : array)
			v++;

		i = 1;
		for (const auto &v: array)
			TESTER_CHECK(v == i++);
	}

	// ("clone")
	{
		auto array1 = array_init<Array<I32>>();
		DEFER(destroy(array1));
		array_push(array1, array_init_from<I32>({1, 2, 3}));

		auto array2 = clone(array1);
		DEFER(destroy(array2));

		for (U64 i = 0; i < array2.count; ++i)
		{
			TESTER_CHECK(array2.count == array1.count);
			for (U64 j = 0; j < array2[i].count; ++j)
			{
				auto v1 = array1[i][j];
				auto v2 = array2[i][j];
				TESTER_CHECK(v1 == v2);
			}
		}
	}

	// ("destroy")
	{
		auto v = array_init<Array<I32>>();
		DEFER(destroy(v));

		array_push(v, array_init_from<I32>({1, 2, 3}));
		array_push(v, array_init_from<I32>({4, 5, 6}));
	}
}

TESTER_TEST("[CONTAINERS]: Stack_Array")
{
	// ("init")
	{
		{
			Stack_Array<U64, 4> array{};
			TESTER_CHECK(array.count == 0);
		}

		{
			Stack_Array array{{1, 2, 3}};
			for (U64 i = 0; i < array.count; ++i)
				TESTER_CHECK(array[i] == I32(i + 1));
			TESTER_CHECK(array.count == 3);
		}

		{
			Stack_Array<U64, 3> array{{1, 2, 3}};
			for (U64 i = 0; i < array.count; ++i)
				TESTER_CHECK(array[i] == i + 1);
			TESTER_CHECK(array.count == 3);
		}
	}
}

TESTER_TEST("[CONTAINERS]: String Byte Ranges")
{
	{
		String s = string_init();
		DEFER(string_deinit(s));
		string_append(s, nullptr, 0);
		TESTER_CHECK(s.count == 0 && s.data[0] == '\0');
		const char bytes[] = {'a', '\0', 'b', 'c'};
		string_append(s, bytes, 3);
		TESTER_CHECK(s.count == 3);
		TESTER_CHECK(s[0] == 'a' && s[1] == '\0' && s[2] == 'b');
		TESTER_CHECK(s.data[s.count] == '\0');
	}

	String source = string_from("abcd");
	DEFER(string_deinit(source));
	const U64 capacities[] = {5, 64};
	for (U64 capacity : capacities)
	{
		String s = string_with_capacity(capacity);
		DEFER(string_deinit(s));
		string_append(s, "abcd");
		string_append(s, source.data + 1, 3);
		TESTER_CHECK(s == "abcdbcd");
		TESTER_CHECK(s.data[s.count] == '\0');
		string_append(s, source);
		TESTER_CHECK(s == "abcdbcdabcd");
		TESTER_CHECK(s.data[s.count] == '\0');
		TESTER_CHECK(source == "abcd");
	}
}

TESTER_TEST("[CONTAINERS]: String Range Replacement")
{
	struct Test_Case
	{
		const char *input;
		U64 start;
		U64 count;
		const char *replacement;
		const char *expected;
	};

	const Test_Case cases[] = {
		{"", 0, 0, "", ""},
		{"", 0, 0, "MPL", "MPL"},
		{"abcd", 0, 0, "x", "xabcd"},
		{"abcd", 4, 0, "xy", "abcdxy"},
		{"abcd", 1, 2, "XYZ", "aXYZd"},
		{"abcd", 1, 2, "x", "axd"},
		{"abcd", 1, 2, "", "ad"},
		{"abcd", 0, 4, "", ""},
		{"abcd", 0, 4, "long replacement", "long replacement"},
		{"abcd", 1, 2, "XY", "aXYd"},
		{"abcd", 2, 2, "X", "abX"}
	};

	for (const Test_Case &entry : cases)
	{
		String input = string_literal(entry.input);
		const U64 capacities[] = {input.count + 1, 64};
		for (U64 capacity : capacities)
		{
			String s = string_with_capacity(capacity);
			DEFER(string_deinit(s));
			string_append(s, input);
			char *data = s.data;

			string_replace(s, entry.start, entry.count, entry.replacement);
			TESTER_CHECK(s == entry.expected);
			TESTER_CHECK(s.data[s.count] == '\0');
			if (s.count < capacity)
				TESTER_CHECK(s.data == data);
		}
	}

	String s = string_from("abcd");
	DEFER(string_deinit(s));
	const char bytes[]    = {'x', '\0', 'y'};
	const char expected[] = {'a', 'x', '\0', 'y', 'd'};
	string_replace(s, 1, 2, bytes, sizeof(bytes));
	TESTER_CHECK((String_View{s.data, s.count} == String_View{expected, sizeof(expected)}));
	TESTER_CHECK(s.data[s.count] == '\0');

	String suffix = string_literal("!");
	string_replace(s, s.count, 0, suffix);
	TESTER_CHECK(s.count == 6 && s[5] == '!' && s.data[6] == '\0');
	string_replace(s, 0, s.count, String_View{bytes, sizeof(bytes)});
	TESTER_CHECK((String_View{s.data, s.count} == String_View{bytes, sizeof(bytes)}));
	TESTER_CHECK(s.data[s.count] == '\0');
	string_replace(s, 0, s.count, nullptr, 0);
	TESTER_CHECK(s.count == 0 && s.data[0] == '\0');
}

TESTER_TEST("[CONTAINERS]: String")
{
	// ("init")
	{
		auto s = string_init();
		TESTER_CHECK(s.count == 0);
		TESTER_CHECK(s.capacity == 1);
		TESTER_CHECK(*s.data == '\0');
		string_deinit(s);

		auto c_string = "Hello, World!";
		s = string_from(c_string);
		TESTER_CHECK(s.count == 13);
		TESTER_CHECK(s.capacity == 14);
		for (U64 i = 0; i < s.count; ++i)
			TESTER_CHECK(s[i] == c_string[i]);
		TESTER_CHECK(s.data[s.count] == '\0');
		string_deinit(s);

		s = string_literal(c_string);
		TESTER_CHECK(s.allocator == nullptr);
		TESTER_CHECK(s.count == 13);
		TESTER_CHECK(s.capacity == 14);
		for (U64 i = 0; i < s.count; ++i)
			TESTER_CHECK(s[i] == c_string[i]);
		TESTER_CHECK(s.data[s.count] == '\0');
		string_deinit(s);

		auto c_string_empty = "";
		s = string_from(c_string_empty);
		TESTER_CHECK(s.count == 0);
		TESTER_CHECK(s.capacity == 1);
		TESTER_CHECK(s.data[s.count] == '\0');
		string_deinit(s);

		s = string_literal(c_string_empty);
		TESTER_CHECK(s.allocator == nullptr);
		TESTER_CHECK(s.count == 0);
		TESTER_CHECK(s.capacity == 1);
		TESTER_CHECK(s.data[s.count] == '\0');
		string_deinit(s);

		auto literal = "Hello, World!";
		s = string_from(literal, literal + 13);
		TESTER_CHECK(s.count == 13);
		TESTER_CHECK(s.capacity == 14);
		for (U64 i = 0; i < 13; ++i)
			TESTER_CHECK(s[i] == literal[i]);
		string_deinit(s);
	}

	// ("copy")
	{
		auto s1 = string_from("Copy");
		DEFER(string_deinit(s1));

		auto s2 = string_copy(s1);
		DEFER(string_deinit(s2));

		TESTER_CHECK(s2.count == s1.count);
		TESTER_CHECK(s2.capacity == s1.capacity);
		for (U64 i = 0; i < s2.count; ++i)
			TESTER_CHECK(s2[i] == s1[i]);
	}

	// ("reserve")
	{
		String s = string_from("abc");
		DEFER(string_deinit(s));

		string_reserve(s, 2);
		TESTER_CHECK(s == "abc");
		TESTER_CHECK(s.count == 3);
		TESTER_CHECK(s.capacity >= 6);
		TESTER_CHECK(s.data[s.count] == '\0');

		char *data = s.data;
		U64 capacity = s.capacity;
		string_reserve(s, 2);
		TESTER_CHECK(s.data == data);
		TESTER_CHECK(s.capacity == capacity);

		string_append(s, 'd', 2);
		TESTER_CHECK(s == "abcdd");
		TESTER_CHECK(s.data == data);
		TESTER_CHECK(s.capacity == capacity);
		TESTER_CHECK(s.data[s.count] == '\0');
	}

	// ("append")
	{
		String s = string_with_capacity(2);
		DEFER(string_deinit(s));

		char *data = s.data;
		string_append(s, 'a');
		TESTER_CHECK(s.data == data);
		TESTER_CHECK(s.capacity == 2 && s.count == 1);
		TESTER_CHECK(s == "a" && s.data[s.count] == '\0');

		string_append(s, 'b');
		TESTER_CHECK(s.capacity > s.count && s.count == 2);
		TESTER_CHECK(s == "ab" && s.data[s.count] == '\0');
	}
	{
		auto s1 = "Hello, ";
		auto s2 = "World";
		auto s3 = string_from("!");

		auto s = string_init();
		string_append(s, s1);
		string_append(s, s2);
		string_append(s, s3);

		TESTER_CHECK(s.count == 13);
		TESTER_CHECK(s.capacity >= 14);

		auto expected = "Hello, World!";
		for (U64 i = 0; i < s.count; ++i)
			TESTER_CHECK(s[i] == expected[i]);
		TESTER_CHECK(s.data[s.count] == '\0');

		string_deinit(s);
		string_deinit(s3);
	}

	//
	// Repeated small appends keep copying and allocation proportional to the
	// final string size. Exercise both heap and arena-backed strings, and keep
	// embedded zero bytes distinct from the trailing terminator.
	//
	{
		memory::Arena_Allocator_Mark mark = memory::temp_allocator_mark();
		DEFER(memory::temp_allocator_reset_to_mark(mark));
		memory::Allocator *allocators[] = {memory::heap_allocator(), memory::temp_allocator()};
		for (memory::Allocator *allocator : allocators)
		{
			String s = string_init(allocator);
			DEFER(string_deinit(s));
			const char bytes[] = {'a', '\0', 'b', 'c'};
			String chunk = string_from(bytes, bytes + sizeof(bytes), allocator);
			DEFER(string_deinit(chunk));
			U64 allocated = s.capacity;
			for (U64 i = 0; i < 4096; ++i)
			{
				U64 capacity = s.capacity;
				string_append(s, chunk);
				if (s.capacity != capacity)
					allocated += s.capacity;
			}
			TESTER_CHECK(s.count == 4096 * sizeof(bytes));
			TESTER_CHECK(s.capacity > s.count);
			TESTER_CHECK(s.data[s.count] == '\0');
			TESTER_CHECK(allocated < s.count * 6);
			bool matches = true;
			for (U64 i = 0; i < s.count; ++i)
				matches = matches && s[i] == bytes[i % sizeof(bytes)];
			TESTER_CHECK(matches);
		}
	}

	//
	// Repeated-character appends also reserve room for the terminator when
	// the character count exactly fills the old capacity.
	//
	{
		String s = string_with_capacity(3);
		DEFER(string_deinit(s));
		U64 allocated = s.capacity;
		for (U64 i = 0; i < 4096; ++i)
		{
			U64 capacity = s.capacity;
			string_append(s, 'x', 3);
			if (s.capacity != capacity)
				allocated += s.capacity;
		}
		TESTER_CHECK(s.count == 4096 * 3);
		TESTER_CHECK(s.capacity > s.count);
		TESTER_CHECK(s.data[s.count] == '\0');
		TESTER_CHECK(allocated < s.count * 6);
		bool matches = true;
		for (char c : s)
			matches = matches && c == 'x';
		TESTER_CHECK(matches);
	}

	// ("to lower/ to upper")
	{
		auto s = string_from("HELLO");
		DEFER(string_deinit(s));

		TESTER_CHECK(string_to_lowercase(s) == "hello");
		TESTER_CHECK(string_to_uppercase(s) == "HELLO");
	}

	// ("find/contains")
	{
		auto s = string_from("Hello World!");
		DEFER(string_deinit(s));

		TESTER_CHECK(string_find_first_of(s, string_literal("Hello")) == 0);
		TESTER_CHECK(string_find_first_of(s, string_literal("World!")) == 6);
		TESTER_CHECK(string_find_first_of(s, string_literal("olleH")) == U64_MAX);

		TESTER_CHECK(string_find_first_of(s, 'H', 0) == 0);
		TESTER_CHECK(string_find_first_of(s, 'W', 0) == 6);

		TESTER_CHECK(string_find_last_of(string_literal("Hello, World. World"), string_literal("Hello")) == 0);
		TESTER_CHECK(string_find_last_of(string_literal("Hello, World. World Hello"), string_literal("World")) == 14);
		TESTER_CHECK(string_find_last_of(string_literal("Hello, World. World Hello"), string_literal("o")) == 24);
		TESTER_CHECK(string_find_last_of(s, 'l') == 9);
		TESTER_CHECK(string_find_last_of(s, '!') == 11);

		TESTER_CHECK(string_contains(s, string_literal("Hello")));
		TESTER_CHECK(string_contains(s, string_literal("World!")));
		TESTER_CHECK(string_contains(s, string_literal("hello"), true));
		TESTER_CHECK(string_contains(s, string_literal("world!"), true));
		TESTER_CHECK(!string_contains(s, string_literal("World!x")));
		TESTER_CHECK(!string_contains(s, string_literal("world!x"), true));
	}

	// ("trim")
	{
		String text = string_from("**  Hello, World!  **");
		DEFER(string_deinit(text));
		char *data = text.data;
		U64 capacity = text.capacity;

		string_trim(text, string_literal("*"));
		TESTER_CHECK(text == "  Hello, World!  ");
		TESTER_CHECK(text.data == data && text.capacity == capacity);
		TESTER_CHECK(text.data[text.count] == '\0');

		string_trim_left(text, " ");
		TESTER_CHECK(text == "Hello, World!  ");
		TESTER_CHECK(text.data == data && text.capacity == capacity);
		TESTER_CHECK(text.data[text.count] == '\0');

		string_trim_right(text, " ");
		TESTER_CHECK(text == "Hello, World!");
		TESTER_CHECK(text.data == data && text.capacity == capacity);
		TESTER_CHECK(text.data[text.count] == '\0');

		string_clear(text);
		string_append(text, "\t Hello, World! \r\n");
		string_trim_whitespace(text);
		TESTER_CHECK(text == "Hello, World!");
		TESTER_CHECK(text.data == data && text.capacity == capacity);
		TESTER_CHECK(text.data[text.count] == '\0');

		string_clear(text);
		string_append(text, "\r\n");
		string_trim_right(text, "\r\n");
		TESTER_CHECK(text.count == 0);
		TESTER_CHECK(text.data[0] == '\0');

		string_append(text, "  ");
		string_trim_left(text, " ");
		TESTER_CHECK(text.count == 0);
		TESTER_CHECK(text.data[0] == '\0');

		string_append(text, " \t\v\f\r\n");
		string_trim_whitespace(text);
		TESTER_CHECK(text.count == 0);
		TESTER_CHECK(text.data == data && text.capacity == capacity);
		TESTER_CHECK(text.data[0] == '\0');
	}

	// ("split")
	{
		{
			auto s = string_from("Hello World!");
			DEFER(string_deinit(s));

			auto splits = string_split(s, ' ');
			DEFER(destroy(splits));

			TESTER_CHECK(splits.count == 2);
			TESTER_CHECK(splits[0] == "Hello");
			TESTER_CHECK(splits[1] == "World!");
		}

		{
			auto s = string_from("Hello, to,, the, new, World!");
			DEFER(string_deinit(s));

			auto splits = string_split(s, ',', false);
			DEFER(destroy(splits));

			TESTER_CHECK(splits.count == 6);
			TESTER_CHECK(splits[0] == "Hello");
			TESTER_CHECK(splits[1] == " to");
			TESTER_CHECK(splits[2] == "");
			TESTER_CHECK(splits[3] == " the");
			TESTER_CHECK(splits[4] == " new");
			TESTER_CHECK(splits[5] == " World!");
		}

		{
			auto s = string_from("Hello, to,, the, new, World!");
			DEFER(string_deinit(s));

			auto splits = string_split(s, ',');
			DEFER(destroy(splits));

			TESTER_CHECK(splits.count == 5);
			TESTER_CHECK(splits[0] == "Hello");
			TESTER_CHECK(splits[1] == " to");
			TESTER_CHECK(splits[2] == " the");
			TESTER_CHECK(splits[3] == " new");
			TESTER_CHECK(splits[4] == " World!");
		}

		{
			auto s = string_from("Hello,split Worldsplit!");
			DEFER(string_deinit(s));

			auto splits = string_split(s, string_literal("split"));
			DEFER(destroy(splits));

			TESTER_CHECK(splits.count == 3);
			TESTER_CHECK(splits[0] == "Hello,");
			TESTER_CHECK(splits[1] == " World");
			TESTER_CHECK(splits[2] == "!");
		}
	}

	// ("replace")
	{
		auto s = string_from("Helloxxx, xxxWorld!xxx", memory::temp_allocator());
		DEFER(string_deinit(s));

		string_replace(s, string_literal("xxx"), string_literal(""));

		auto expected = "Hello, World!";
		TESTER_CHECK(s.count == 13);
		for (U64 i = 0; i < s.count; ++i)
			TESTER_CHECK(s[i] == expected[i]);
		TESTER_CHECK(s.data[s.count] == '\0');

		auto s2 = string_from("Helloxxx, xxxWorld!xxx", memory::temp_allocator());
		string_replace_first_occurance(s2, "xxx", "", 5);
		TESTER_CHECK(s2 == "Hello, xxxWorld!xxx");
		string_replace_first_occurance(s2, "xxx", "", 10);
		TESTER_CHECK(s2 == "Hello, xxxWorld!");
		string_replace_first_occurance(s2, "xxx", "");
		TESTER_CHECK(s2 == "Hello, World!");

		auto s3 = string_from("xxxHelloxxxxxxWorldxxx", memory::temp_allocator());
		string_replace(s3, "xxx", "-");
		TESTER_CHECK(s3 == "-Hello--World-");

		auto s4 = string_from("aaaa", memory::temp_allocator());
		string_replace(s4, "aa", "b");
		TESTER_CHECK(s4 == "bb");
	}

	// ("starts with")
	{
		auto s = string_from("Hello, World!");
		DEFER(string_deinit(s));

		TESTER_CHECK(string_starts_with(s, string_literal("Hello")) == true);
		TESTER_CHECK(string_starts_with(s, string_literal("ello")) == false);

		TESTER_CHECK(string_starts_with(s, "Hello") == true);
		TESTER_CHECK(string_starts_with(s, "ello") == false);

		TESTER_CHECK(string_starts_with("Hello, World!", s) == true);
		TESTER_CHECK(string_starts_with("World, Hello!", s) == false);

		TESTER_CHECK(string_starts_with("Hello", "H") == true);
		TESTER_CHECK(string_starts_with("Hello", "e") == false);
	}

	// ("ends with")
	{
		auto s = string_from("Hello, World!");
		DEFER(string_deinit(s));

		TESTER_CHECK(string_ends_with(s, string_literal("World!")) == true);
		TESTER_CHECK(string_ends_with(s, string_literal("Hello")) == false);

		TESTER_CHECK(string_ends_with(s, "World!") == true);
		TESTER_CHECK(string_ends_with(s, "Hello") == false);

		TESTER_CHECK(string_ends_with("Hello, World!", s) == true);
		TESTER_CHECK(string_ends_with("World, Hello!", s) == false);

		TESTER_CHECK(string_ends_with("Hello", "o") == true);
		TESTER_CHECK(string_ends_with("Hello", "H") == false);
	}

	// ("clear")
	{
		auto s = string_from("Hello, World!");
		DEFER(string_deinit(s));

		string_clear(s);

		TESTER_CHECK(s.count == 0);
		TESTER_CHECK(s.data[s.count] == '\0');
	}

	// ("equal")
	{
		auto s1 = string_from("Hello");
		auto s2 = string_from("World");
		auto s3 = string_from("Hello");
		auto s4 = string_from("");

		TESTER_CHECK(s1 != s2);
		TESTER_CHECK(s1 == s3);
		TESTER_CHECK(s1 == "Hello");
		TESTER_CHECK(s1 != "World");
		TESTER_CHECK("Hello" == s1);
		TESTER_CHECK("World" != s1);
		TESTER_CHECK(s4 == "");
		TESTER_CHECK(s4 != "Hello");

		string_deinit(s1);
		string_deinit(s2);
		string_deinit(s3);
		string_deinit(s4);
	}
}

struct Foo
{
	I32 x;

	inline bool
	operator==(const Foo &other) const
	{
		return x == other.x;
	}

	inline bool
	operator!=(const Foo &other) const
	{
		return !operator==(other);
	}
};

inline static U64
hash(const Foo &value)
{
	return hash_fnv_x32(&value.x, sizeof(value.x));
}

inline static Foo
clone(const Foo &other, memory::Allocator *)
{
	return other;
}

inline static void
destroy(Foo &) {}

TESTER_TEST("[CONTAINERS]: Hash_Table")
{
	// Updating a colliding key must probe past an earlier deletion.
	{
		constexpr I32 capacity = 8;
		Hash_Table<I32, I32> table = hash_table_init_with_capacity<I32, I32>(capacity);
		DEFER(hash_table_deinit(table));
		hash_table_insert(table, 0, 0);
		hash_table_insert(table, capacity, capacity);
		hash_table_insert(table, capacity * 2, capacity * 2);
		TESTER_CHECK(hash_table_remove(table, 0));
		hash_table_insert(table, capacity, 99);
		TESTER_CHECK(table.count == 2);
		const Hash_Table_Entry<const I32, I32> *entry = hash_table_find(table, capacity);
		TESTER_CHECK(entry != nullptr && entry->value == 99);
	}

	// Repeated removals can leave every slot marked deleted.
	{
		constexpr I32 capacity = 8;
		Hash_Table<I32, I32> table = hash_table_init_with_capacity<I32, I32>(capacity);
		DEFER(hash_table_deinit(table));
		for (I32 key = 0; key < capacity; ++key)
		{
			hash_table_insert(table, key, key);
			TESTER_CHECK(hash_table_remove(table, key));
		}
		hash_table_insert(table, capacity, 99);
		TESTER_CHECK(table.count == 1);
		const Hash_Table_Entry<const I32, I32> *entry = hash_table_find(table, capacity);
		TESTER_CHECK(entry != nullptr && entry->value == 99);
	}

	// Repeated insertions and removals must leave room for short probes.
	{
		constexpr I32 capacity = 64;
		constexpr I32 count = capacity / 2;
		Hash_Table<I32, I32> table = hash_table_init_with_capacity<I32, I32>(capacity);
		DEFER(hash_table_deinit(table));
		for (I32 key = 0; key < count; key++)
			hash_table_insert(table, key, key);

		for (I32 key = count; key < capacity * 4; key++)
		{
			TESTER_CHECK(hash_table_remove(table, key - count));
			hash_table_insert(table, key, key);
		}
		TESTER_CHECK(table.count == count);
		for (I32 key = capacity * 4 - count; key < capacity * 4; key++)
		{
			const Hash_Table_Entry<const I32, I32> *entry = hash_table_find(table, key);
			TESTER_CHECK(entry != nullptr && entry->value == key);
		}

		U64 empty_count = 0;
		for (const Hash_Table_Slot &slot : table.slots)
			if (slot.flags == HASH_TABLE_SLOT_FLAGS_EMPTY)
				++empty_count;
		TESTER_CHECK(empty_count >= table.capacity / 4);
	}

	// Regularly spaced arena pointers must not form long probe chains.
	{
		memory::Arena_Allocator_Mark mark = memory::temp_allocator_mark();
		DEFER(memory::temp_allocator_reset_to_mark(mark));

		const U64 count = 256;
		const U64 strides[] = {16, 64, 4096};
		const U8 *data = (const U8 *)memory::allocate(memory::temp_allocator(), count * 4096, 4096).data;
		for (U64 stride : strides)
		{
			Hash_Table<const U8 *, U64> table = hash_table_init_with_capacity<const U8 *, U64>(count * 2, memory::temp_allocator());
			for (U64 i = 0; i < count; ++i)
				hash_table_insert(table, data + i * stride, i);

			U64 probes = 0;
			for (U64 i = 0; i < table.capacity; ++i)
			{
				const Hash_Table_Slot &slot = table.slots[i];
				if (slot.flags == HASH_TABLE_SLOT_FLAGS_USED)
					probes += ((i - slot.hash_value) & (table.capacity - 1)) + 1;
			}
			TESTER_CHECK(table.count == count);
			TESTER_CHECK(probes < count * 8);

			hash_table_reserve(table, table.capacity);
			for (U64 i = 0; i < count; ++i)
			{
				const Hash_Table_Entry<const U8 * const, U64> *entry = hash_table_find(table, data + i * stride);
				TESTER_CHECK(entry != nullptr && entry->value == i);
			}

			for (U64 i = 0; i < count; i += 2)
				hash_table_remove(table, data + i * stride);
			TESTER_CHECK(table.count == count / 2);
			for (U64 i = 0; i < count; ++i)
			{
				const Hash_Table_Entry<const U8 * const, U64> *entry = hash_table_find(table, data + i * stride);
				if (i % 2 == 0)
					TESTER_CHECK(entry == nullptr);
				else
					TESTER_CHECK(entry != nullptr && entry->value == i);
			}
		}
	}

	// ("init")
	{
		{
			Hash_Table<const char *, const char *> table = hash_table_init<const char *, const char *>();
			DEFER(hash_table_deinit(table));

			TESTER_CHECK(table.count    == 0);
			TESTER_CHECK(table.capacity == 0);

			TESTER_CHECK(table.slots.data     == nullptr);
			TESTER_CHECK(table.slots.count    == 0);
			TESTER_CHECK(table.slots.capacity == 0);
		}

		{
			auto table = hash_table_init_with_capacity<I32, const char *>(62, memory::temp_allocator());
			TESTER_CHECK(table.count == 0);
			TESTER_CHECK(table.capacity == 64);

			TESTER_CHECK(table.slots.data     != nullptr);
			TESTER_CHECK(table.slots.count    == 64);
			TESTER_CHECK(table.slots.capacity == 64);

			hash_table_insert(table, 1, (const char *)"Hello");
			hash_table_insert(table, 2, (const char *)"World!");

			TESTER_CHECK(table.count == 2);
			TESTER_CHECK(table.capacity == 64);
		}

		{
			auto table = hash_table_init_from<I32, const char *>({ {1, "Hello"}, {2, "World!"} }, memory::temp_allocator());

			TESTER_CHECK(table.count == 2);
			TESTER_CHECK(table.capacity == 8);

			TESTER_CHECK(table.slots.data     != nullptr);
			TESTER_CHECK(table.slots.count    == 8);
			TESTER_CHECK(table.slots.capacity == 8);

			TESTER_CHECK(table.entries[0].key == 1);
			TESTER_CHECK(::strcmp(table.entries[0].value, "Hello") == 0);

			TESTER_CHECK(table.entries[1].key == 2);
			TESTER_CHECK(::strcmp(table.entries[1].value, "World!") == 0);
		}

		{
			Hash_Table<I32, I32> table = {};
			DEFER(hash_table_deinit(table));

			hash_table_insert(table, 1, 1);
			hash_table_insert(table, 2, 2);

			TESTER_CHECK(table.count == 2);
			TESTER_CHECK(table.capacity == 8);

			TESTER_CHECK(table.slots.data     != nullptr);
			TESTER_CHECK(table.slots.count    == 8);
			TESTER_CHECK(table.slots.capacity == 8);

			TESTER_CHECK(table.entries[0].key == 1);
			TESTER_CHECK(table.entries[0].value == 1);

			TESTER_CHECK(table.entries[1].key == 2);
			TESTER_CHECK(table.entries[1].value == 2);
		}
	}

	// ("operator[]")
	{
		Hash_Table<I32, I32> table = {};
		DEFER(hash_table_deinit(table));

		hash_table_insert(table, 1, 1);
		hash_table_insert(table, 2, 2);

		table[1] = 3;

		TESTER_CHECK(table.count == 2);
		TESTER_CHECK(table.capacity == 8);
		TESTER_CHECK(hash_table_find(table, 1)->value == 3);

		TESTER_CHECK(table.entries[0].key == 1);
		TESTER_CHECK(table.entries[0].value == 3);

		TESTER_CHECK(table.entries[1].key == 2);
		TESTER_CHECK(table.entries[1].value == 2);

		TESTER_CHECK(table[1] == 3);

		I32 x = table[1];
		TESTER_CHECK(x == 3);

		const I32 &xx = table[1];
		TESTER_CHECK(xx == 3);

		I32 &y = table[1];
		y = 1;

		TESTER_CHECK(table.entries[0].key == 1);
		TESTER_CHECK(table.entries[0].value == 1);

		table[5] = 0;
		TESTER_CHECK(table[5] == 0);

		TESTER_CHECK(table.entries[2].key == 5);
		TESTER_CHECK(table.entries[2].value == 0);
	}

	// ("const char *")
	{
		Hash_Table<const char *, const char *> table = hash_table_init<const char *, const char *>();
		DEFER(hash_table_deinit(table));

		TESTER_CHECK(table.count    == 0);
		TESTER_CHECK(table.capacity == 0);

		const char *key   = "Hello";
		const char *value = "World!";
		hash_table_insert(table, key, value);

		TESTER_CHECK(table.entries.count == 1);

		TESTER_CHECK(table.count == 1);
		TESTER_CHECK(hash_table_find(table, key) != nullptr);
		TESTER_CHECK(hash_table_find(table, value) == nullptr);

		TESTER_CHECK(::strcmp(hash_table_find(table, key)->key, "Hello") == 0);
		TESTER_CHECK(::strcmp(hash_table_find(table, key)->value, "World!") == 0);

		const char *dumb_value = "new world!";
		hash_table_insert(table, key, dumb_value);

		TESTER_CHECK(table.entries.count == 1);

		TESTER_CHECK(table.count == 1);
		TESTER_CHECK(::strcmp(hash_table_find(table, key)->key, "Hello") == 0);
		TESTER_CHECK(::strcmp(hash_table_find(table, key)->value, "World!") != 0);
		TESTER_CHECK(::strcmp(hash_table_find(table, key)->value, "new world!") == 0);

		const char *key2   = "Hi";
		const char *value2 = "Again";
		hash_table_insert(table, key2, value2);
		TESTER_CHECK(table.count == 2);

		TESTER_CHECK(table.entries.count == 2);

		TESTER_CHECK(hash_table_find(table, key) != nullptr);
		TESTER_CHECK(hash_table_find(table, key2) != nullptr);
		TESTER_CHECK(hash_table_find(table, value2) == nullptr);

		TESTER_CHECK(hash_table_remove(table, key));
		TESTER_CHECK(table.count == 1);
		TESTER_CHECK(hash_table_find(table, key) == nullptr);

		TESTER_CHECK(table.entries.count == 1);

		TESTER_CHECK(hash_table_find(table, key2) != nullptr);
		TESTER_CHECK(hash_table_remove(table, key2));
		TESTER_CHECK(table.count == 0);
		TESTER_CHECK(hash_table_find(table, key2) == nullptr);

		TESTER_CHECK(table.entries.count == 0);
	}

	// ("i32, Foo")
	{
		Hash_Table<I32, Foo> table = hash_table_init<I32, Foo>();
		DEFER(hash_table_deinit(table));

		I32 key = 1;
		Foo value = Foo{1};

		hash_table_insert(table, key, value);

		TESTER_CHECK(table.count == 1);
		TESTER_CHECK(hash_table_find(table, key) != nullptr);

		TESTER_CHECK(hash_table_find(table, key)->key == 1);
		TESTER_CHECK(hash_table_find(table, key)->value == Foo{1});

		hash_table_insert(table, key, Foo{3});

		TESTER_CHECK(table.count == 1);
		TESTER_CHECK(hash_table_find(table, key)->key == 1);
		TESTER_CHECK(hash_table_find(table, key)->value != Foo{1});
		TESTER_CHECK(hash_table_find(table, key)->value == Foo{3});

		I32 key2   = 2;
		Foo value2 = Foo{2};
		hash_table_insert(table, key2, value2);
		TESTER_CHECK(table.count == 2);

		TESTER_CHECK(hash_table_find(table, key) != nullptr);
		TESTER_CHECK(hash_table_find(table, key2) != nullptr);

		TESTER_CHECK(hash_table_remove(table, key));
		TESTER_CHECK(table.count == 1);
		TESTER_CHECK(hash_table_find(table, key) == nullptr);
		TESTER_CHECK(hash_table_find(table, key2) != nullptr);
		TESTER_CHECK(hash_table_remove(table, key2));
		TESTER_CHECK(table.count == 0);
		TESTER_CHECK(hash_table_find(table, key2) == nullptr);
	}

	// ("reserve")
	{
		Hash_Table<I32, I32> table = hash_table_init<I32, I32>(memory::temp_allocator());

		hash_table_reserve(table, 100);

		TESTER_CHECK(table.count == 0);
		TESTER_CHECK(table.capacity == 128);

		TESTER_CHECK(table.slots.data     != nullptr);
		TESTER_CHECK(table.slots.count    == 128);
		TESTER_CHECK(table.slots.capacity == 128);

		hash_table_reserve(table, 100);

		TESTER_CHECK(table.count == 0);
		TESTER_CHECK(table.capacity == 128);

		TESTER_CHECK(table.slots.data     != nullptr);
		TESTER_CHECK(table.slots.count    == 128);
		TESTER_CHECK(table.slots.capacity == 128);

		for (I32 i = 0; i < 50; ++i)
			hash_table_insert(table, i, i);

		hash_table_reserve(table, 100);

		TESTER_CHECK(table.count == 50);
		TESTER_CHECK(table.capacity == 256);

		TESTER_CHECK(table.slots.data     != nullptr);
		TESTER_CHECK(table.slots.count    == 256);
		TESTER_CHECK(table.slots.capacity == 256);
	}

	// ("remove")
	{
		// ("unordered")
		{
			Hash_Table<I32, I32> table = {};
			DEFER(hash_table_deinit(table));

			TESTER_CHECK(hash_table_remove(table, 0) == false);
			hash_table_insert(table, 1, 1);
			TESTER_CHECK(hash_table_remove(table, 1) == true);
		}

		// ("ordered")
		{
			Hash_Table<I32, I32> table = {};
			DEFER(hash_table_deinit(table));
			hash_table_insert(table, 1, 1);
			hash_table_insert(table, 2, 2);
			hash_table_insert(table, 3, 3);
			hash_table_insert(table, 4, 4);
			hash_table_insert(table, 5, 5);
			hash_table_insert(table, 6, 6);

			TESTER_CHECK(hash_table_remove_ordered(table, 0) == false);
			TESTER_CHECK(hash_table_remove_ordered(table, 1) == true);
			TESTER_CHECK(hash_table_remove_ordered(table, 3) == true);
			TESTER_CHECK(hash_table_remove_ordered(table, 5) == true);

			TESTER_CHECK(table.entries.count == 3);

			TESTER_CHECK(table.entries[0].key   == 2);
			TESTER_CHECK(table.entries[0].value == 2);

			TESTER_CHECK(table.entries[1].key   == 4);
			TESTER_CHECK(table.entries[1].value == 4);

			TESTER_CHECK(table.entries[2].key   == 6);
			TESTER_CHECK(table.entries[2].value == 6);

			TESTER_CHECK(hash_table_find(table, 1) == nullptr);
			TESTER_CHECK(hash_table_find(table, 3) == nullptr);
			TESTER_CHECK(hash_table_find(table, 5) == nullptr);

			TESTER_CHECK(hash_table_find(table, 2) != nullptr);
			TESTER_CHECK(hash_table_find(table, 2)->key == 2);
			TESTER_CHECK(hash_table_find(table, 2)->value == 2);

			TESTER_CHECK(hash_table_find(table, 4) != nullptr);
			TESTER_CHECK(hash_table_find(table, 4)->key == 4);
			TESTER_CHECK(hash_table_find(table, 4)->value == 4);

			TESTER_CHECK(hash_table_find(table, 6) != nullptr);
			TESTER_CHECK(hash_table_find(table, 6)->key == 6);
			TESTER_CHECK(hash_table_find(table, 6)->value == 6);
		}
	}

	// ("resize")
	{
		Hash_Table<I32, F32> table = hash_table_init<I32, F32>(memory::temp_allocator());

		for (I32 i = 0; i < 100; ++i)
			hash_table_insert(table, i, i + 0.5f);

		TESTER_CHECK(table.count == 100);
		TESTER_CHECK(table.capacity == 256);

		I32 j = 0;
		for (const auto &entry : table)
			TESTER_CHECK(entry.key == j++);

		for (I32 i = 0; i < 100; ++i)
		{
			auto pair = hash_table_find(table, i);
			TESTER_CHECK(pair != nullptr);
			TESTER_CHECK(pair->key == i);
			TESTER_CHECK(pair->value == (i + 0.5f));
		}

		for (I32 i = 0; i < 100; ++i)
		{
			TESTER_CHECK(hash_table_remove(table, i) == true);
			TESTER_CHECK(hash_table_find(table, i) == nullptr);
			TESTER_CHECK(table.count == U64(99 - i));
		}

		for (I32 i = 0; i < 100; ++i)
		{
			TESTER_CHECK(hash_table_remove(table, i) == false);
			TESTER_CHECK(hash_table_find(table, i) == nullptr);
		}

		TESTER_CHECK(table.count == 0);
		TESTER_CHECK(table.capacity == 8);
	}

	// ("clear")
	{
		Hash_Table<I32, I32> table = hash_table_init<I32, I32>(memory::temp_allocator());

		for (I32 i = 0; i < 10; ++i)
			hash_table_insert(table, i, i + 1);

		TESTER_CHECK(table.count == 10);
		TESTER_CHECK(table.capacity == 16);

		I32 j = 0;
		for (auto &entry : table)
		{
			TESTER_CHECK(entry.key == j++);
			TESTER_CHECK(entry.value == j);
		}

		hash_table_clear(table);

		TESTER_CHECK(table.count == 0);
		TESTER_CHECK(table.capacity == 16);

		for (I32 i = 0; i < 10; ++i)
			TESTER_CHECK(hash_table_find(table, i) == nullptr);
	}

	// ("copy/clone/destroy")
	{
		Hash_Table<I32, I32> table1 = hash_table_init<I32, I32>();
		DEFER(destroy(table1));

		TESTER_CHECK(table1.count    == 0);
		TESTER_CHECK(table1.capacity == 0);

		for (I32 i = 0; i < 10; ++i)
			hash_table_insert(table1, i, i + 1);

		TESTER_CHECK(table1.count    == 10);
		TESTER_CHECK(table1.capacity == 16);

		auto table2 = hash_table_copy(table1);
		DEFER(destroy(table2));

		TESTER_CHECK(table2.count == 10);
		TESTER_CHECK(table2.capacity == 16);

		I32 j = 0;
		for (auto &entry : table2)
		{
			TESTER_CHECK(entry.key == j++);
			TESTER_CHECK(entry.value == j);
		}

		auto table3 = hash_table_init<Foo, I32>();
		DEFER(destroy(table3));

		for (I32 i = 0; i < 10; ++i)
			hash_table_insert(table3, Foo{i}, i + 10);

		TESTER_CHECK(table3.count == 10);
		TESTER_CHECK(table3.capacity == 16);

		I32 k = 0;
		for (const auto &entry : table3)
		{
			TESTER_CHECK(entry.key == Foo{k});
			TESTER_CHECK(entry.value == k + 10);
			++k;
		}

		auto table4 = clone(table3);
		DEFER(destroy(table4));

		TESTER_CHECK(table4.count == 10);
		TESTER_CHECK(table4.capacity == 16);

		k = 0;
		for (const auto &entry : table4)
		{
			TESTER_CHECK(entry.key == Foo{k});
			TESTER_CHECK(entry.value == k + 10);
			++k;
		}
	}

	// ("user defined key [Foo]")
	{
		Hash_Table<Foo, I32> table = hash_table_init<Foo, I32>(memory::temp_allocator());

		TESTER_CHECK(table.count    == 0);
		TESTER_CHECK(table.capacity == 0);

		for (I32 i = 0; i < 10; ++i)
			hash_table_insert(table, Foo{i}, i + 1);

		TESTER_CHECK(table.count == 10);
		TESTER_CHECK(table.capacity == 16);

		I32 j = 0;
		for (const auto &entry : table)
		{
			TESTER_CHECK(entry.key == Foo{j++});
			TESTER_CHECK(entry.value == j);
		}
	}
}

TESTER_TEST("[CONTAINERS]: Hash_Set")
{
	// ("init")
	{
		{
			Hash_Set<const char *> set = hash_set_init<const char *>();
			DEFER(hash_set_deinit(set));

			TESTER_CHECK(set.count    == 0);
			TESTER_CHECK(set.capacity == 0);

			TESTER_CHECK(set.slots.data     == nullptr);
			TESTER_CHECK(set.slots.count    == 0);
			TESTER_CHECK(set.slots.capacity == 0);
		}

		{
			auto set = hash_set_init_with_capacity<I32>(62, memory::temp_allocator());
			TESTER_CHECK(set.count == 0);
			TESTER_CHECK(set.capacity == 64);

			TESTER_CHECK(set.slots.data     != nullptr);
			TESTER_CHECK(set.slots.count    == 64);
			TESTER_CHECK(set.slots.capacity == 64);

			hash_set_insert(set, 1);
			hash_set_insert(set, 2);

			TESTER_CHECK(set.count == 2);
			TESTER_CHECK(set.capacity == 64);
		}

		{
			auto set = hash_set_init_from<I32>({1, 2}, memory::temp_allocator());

			TESTER_CHECK(set.count == 2);
			TESTER_CHECK(set.capacity == 8);

			TESTER_CHECK(set.slots.data     != nullptr);
			TESTER_CHECK(set.slots.count    == 8);
			TESTER_CHECK(set.slots.capacity == 8);

			TESTER_CHECK(set.entries[0].key == 1);
			TESTER_CHECK(set.entries[1].key == 2);
		}

		{
			Hash_Set<I32> set = {};
			DEFER(hash_set_deinit(set));

			hash_set_insert(set, 1);
			hash_set_insert(set, 2);

			TESTER_CHECK(set.count == 2);
			TESTER_CHECK(set.capacity == 8);

			TESTER_CHECK(set.slots.data     != nullptr);
			TESTER_CHECK(set.slots.count    == 8);
			TESTER_CHECK(set.slots.capacity == 8);

			TESTER_CHECK(set.entries[0].key == 1);
			TESTER_CHECK(set.entries[1].key == 2);
		}
	}

	// ("const char *")
	{
		Hash_Set<const char *> set = hash_set_init<const char *>();
		DEFER(hash_set_deinit(set));

		TESTER_CHECK(set.count    == 0);
		TESTER_CHECK(set.capacity == 0);

		const char *key = "Hello";
		hash_set_insert(set, key);

		TESTER_CHECK(set.entries.count == 1);

		TESTER_CHECK(set.count == 1);
		auto *k1 = hash_set_find(set, key);
		TESTER_CHECK(k1 != nullptr);
		TESTER_CHECK(*k1 != nullptr);
		TESTER_CHECK(*k1 == key);
		TESTER_CHECK(*k1 == string_literal("Hello"));

		hash_set_insert(set, key);

		TESTER_CHECK(set.entries.count == 1);

		TESTER_CHECK(set.count == 1);
		TESTER_CHECK(*hash_set_find(set, key) == string_literal("Hello"));

		const char *key2 = "Hi";
		hash_set_insert(set, key2);
		TESTER_CHECK(set.count == 2);

		TESTER_CHECK(set.entries.count == 2);

		const char *k2 = "hi";
		TESTER_CHECK(hash_set_find(set, key) != nullptr);
		TESTER_CHECK(hash_set_find(set, key2) != nullptr);
		TESTER_CHECK(hash_set_find(set, k2) == nullptr);

		TESTER_CHECK(hash_set_remove(set, key));
		TESTER_CHECK(set.count == 1);
		TESTER_CHECK(hash_set_find(set, key) == nullptr);

		TESTER_CHECK(set.entries.count == 1);

		TESTER_CHECK(hash_set_find(set, key2) != nullptr);
		TESTER_CHECK(hash_set_remove(set, key2));
		TESTER_CHECK(set.count == 0);
		TESTER_CHECK(hash_set_find(set, key2) == nullptr);

		TESTER_CHECK(set.entries.count == 0);
	}

	// ("i32, Foo")
	{
		Hash_Set<I32> set = hash_set_init<I32>();
		DEFER(hash_set_deinit(set));

		I32 key = 1;
		hash_set_insert(set, key);

		TESTER_CHECK(set.count == 1);
		TESTER_CHECK(hash_set_find(set, key) != nullptr);

		TESTER_CHECK(hash_set_find(set, key) != nullptr);
		TESTER_CHECK(*hash_set_find(set, key) == 1);

		hash_set_insert(set, key);
		TESTER_CHECK(set.count == 1);
		TESTER_CHECK(hash_set_find(set, key) != nullptr);
		TESTER_CHECK(*hash_set_find(set, key) == 1);

		I32 key2   = 2;
		hash_set_insert(set, key2);
		TESTER_CHECK(set.count == 2);

		TESTER_CHECK(hash_set_find(set, key) != nullptr);
		TESTER_CHECK(hash_set_find(set, key2) != nullptr);

		TESTER_CHECK(hash_set_remove(set, key));
		TESTER_CHECK(set.count == 1);
		TESTER_CHECK(hash_set_find(set, key) == nullptr);
		TESTER_CHECK(hash_set_find(set, key2) != nullptr);
		TESTER_CHECK(hash_set_remove(set, key2));
		TESTER_CHECK(set.count == 0);
		TESTER_CHECK(hash_set_find(set, key2) == nullptr);
	}

	// ("reserve")
	{
		Hash_Set<I32> set = hash_set_init<I32>(memory::temp_allocator());

		hash_set_reserve(set, 100);

		TESTER_CHECK(set.count == 0);
		TESTER_CHECK(set.capacity == 128);

		TESTER_CHECK(set.slots.data     != nullptr);
		TESTER_CHECK(set.slots.count    == 128);
		TESTER_CHECK(set.slots.capacity == 128);

		hash_set_reserve(set, 100);

		TESTER_CHECK(set.count == 0);
		TESTER_CHECK(set.capacity == 128);

		TESTER_CHECK(set.slots.data     != nullptr);
		TESTER_CHECK(set.slots.count    == 128);
		TESTER_CHECK(set.slots.capacity == 128);

		for (I32 i = 0; i < 50; ++i)
			hash_set_insert(set, i);

		hash_set_reserve(set, 100);

		TESTER_CHECK(set.count == 50);
		TESTER_CHECK(set.capacity == 256);

		TESTER_CHECK(set.slots.data     != nullptr);
		TESTER_CHECK(set.slots.count    == 256);
		TESTER_CHECK(set.slots.capacity == 256);
	}

	// ("remove")
	{
		// ("unordered")
		{
			Hash_Set<I32> set = {};
			DEFER(hash_set_deinit(set));

			TESTER_CHECK(hash_set_remove(set, 0) == false);
			hash_set_insert(set, 1);
			TESTER_CHECK(hash_set_remove(set, 1) == true);
		}

		// ("ordered")
		{
			Hash_Set<I32> set = {};
			DEFER(hash_set_deinit(set));
			hash_set_insert(set, 1);
			hash_set_insert(set, 2);
			hash_set_insert(set, 3);
			hash_set_insert(set, 4);
			hash_set_insert(set, 5);
			hash_set_insert(set, 6);

			TESTER_CHECK(hash_set_remove_ordered(set, 0) == false);
			TESTER_CHECK(hash_set_remove_ordered(set, 1) == true);
			TESTER_CHECK(hash_set_remove_ordered(set, 3) == true);
			TESTER_CHECK(hash_set_remove_ordered(set, 5) == true);

			TESTER_CHECK(set.entries.count == 3);

			TESTER_CHECK(set.entries[0].key == 2);
			TESTER_CHECK(set.entries[1].key == 4);
			TESTER_CHECK(set.entries[2].key == 6);

			TESTER_CHECK(hash_set_find(set, 1) == nullptr);
			TESTER_CHECK(hash_set_find(set, 3) == nullptr);
			TESTER_CHECK(hash_set_find(set, 5) == nullptr);

			TESTER_CHECK(hash_set_find(set, 2) != nullptr);
			TESTER_CHECK(*hash_set_find(set, 2) == 2);

			TESTER_CHECK(hash_set_find(set, 4) != nullptr);
			TESTER_CHECK(*hash_set_find(set, 4) == 4);

			TESTER_CHECK(hash_set_find(set, 6) != nullptr);
			TESTER_CHECK(*hash_set_find(set, 6) == 6);
		}
	}

	// ("resize")
	{
		Hash_Set<I32> set = hash_set_init<I32>(memory::temp_allocator());

		for (I32 i = 0; i < 100; ++i)
			hash_set_insert(set, i);

		TESTER_CHECK(set.count == 100);
		TESTER_CHECK(set.capacity == 256);

		I32 j = 0;
		for (const auto &entry : set)
			TESTER_CHECK(entry == j++);

		for (I32 i = 0; i < 100; ++i)
		{
			auto entry = hash_set_find(set, i);
			TESTER_CHECK(entry != nullptr);
			TESTER_CHECK(*entry == i);
		}

		for (I32 i = 0; i < 100; ++i)
		{
			TESTER_CHECK(hash_set_remove(set, i) == true);
			TESTER_CHECK(hash_set_find(set, i) == nullptr);
			TESTER_CHECK(set.count == U64(99 - i));
		}

		for (I32 i = 0; i < 100; ++i)
		{
			TESTER_CHECK(hash_set_remove(set, i) == false);
			TESTER_CHECK(hash_set_find(set, i) == nullptr);
		}

		TESTER_CHECK(set.count == 0);
		TESTER_CHECK(set.capacity == 8);
	}

	// ("clear")
	{
		Hash_Set<I32> set = hash_set_init<I32>(memory::temp_allocator());

		for (I32 i = 0; i < 10; ++i)
			hash_set_insert(set, i);

		TESTER_CHECK(set.count == 10);
		TESTER_CHECK(set.capacity == 16);

		I32 j = 0;
		for (const auto &entry : set)
			TESTER_CHECK(entry == j++);

		hash_set_clear(set);

		TESTER_CHECK(set.count == 0);
		TESTER_CHECK(set.capacity == 16);

		for (I32 i = 0; i < 10; ++i)
			TESTER_CHECK(hash_set_find(set, i) == nullptr);
	}

	// ("copy/clone/destroy")
	{
		Hash_Set<I32> set1 = hash_set_init<I32>();
		DEFER(destroy(set1));

		TESTER_CHECK(set1.count    == 0);
		TESTER_CHECK(set1.capacity == 0);

		for (I32 i = 0; i < 10; ++i)
			hash_set_insert(set1, i);

		TESTER_CHECK(set1.count    == 10);
		TESTER_CHECK(set1.capacity == 16);

		auto set2 = hash_set_copy(set1);
		DEFER(destroy(set2));

		TESTER_CHECK(set2.count == 10);
		TESTER_CHECK(set2.capacity == 16);

		I32 j = 0;
		for (const auto &entry : set2)
			TESTER_CHECK(entry == j++);

		auto set3 = hash_set_init<Foo>();
		DEFER(destroy(set3));

		for (I32 i = 0; i < 10; ++i)
			hash_set_insert(set3, Foo{i});

		TESTER_CHECK(set3.count == 10);
		TESTER_CHECK(set3.capacity == 16);

		I32 k = 0;
		for (const auto &entry : set3)
		{
			TESTER_CHECK(entry == Foo{k});
			++k;
		}

		auto set4 = clone(set3);
		DEFER(destroy(set4));

		TESTER_CHECK(set4.count == 10);
		TESTER_CHECK(set4.capacity == 16);

		k = 0;
		for (const auto &entry : set4)
		{
			TESTER_CHECK(entry == Foo{k});
			++k;
		}
	}

	// ("user defined entry [Foo]")
	{
		Hash_Set<Foo> table = hash_set_init<Foo>(memory::temp_allocator());

		TESTER_CHECK(table.count    == 0);
		TESTER_CHECK(table.capacity == 0);

		for (I32 i = 0; i < 10; ++i)
			hash_set_insert(table, Foo{i});

		TESTER_CHECK(table.count == 10);
		TESTER_CHECK(table.capacity == 16);

		I32 j = 0;
		for (const auto &entry : table)
			TESTER_CHECK(entry == Foo{j++});
	}
}

TESTER_TEST("[CONTAINERS]: String Interner")
{
	memory::Arena_Allocator_Mark mark = memory::temp_allocator_mark();
	DEFER(memory::temp_allocator_reset_to_mark(mark));

	String_Interner interner = string_interner_init();
	DEFER(string_interner_deinit(interner));

	String_View text = string_interner_intern(interner, "STRING");
	TESTER_CHECK(text == "STRING");
	TESTER_CHECK(text.count == 6 && text.data[6] == '\0');
	TESTER_CHECK(text.data == string_interner_intern(interner, "STRING").data);
	TESTER_CHECK(text.data == string_interner_intern(interner, string_literal("STRING")).data);
	TESTER_CHECK(text.data == string_interner_intern(interner, String_View {"STRING!", 6}).data);

	const char *source = "This is a test STRING";
	memory::Arena_Allocator_Mark before = memory::temp_allocator_mark();
	TESTER_CHECK(text.data == string_interner_intern(interner, source + 15, source + 21).data);
	TESTER_CHECK(text.data == string_interner_intern(interner, source + 15, U64(6)).data);
	TESTER_CHECK(before.arena_used == memory::temp_allocator_mark().arena_used);

	char bytes[] = {'a', '\0', 'b'};
	String_View embedded = string_interner_intern(interner, view_from(bytes));
	TESTER_CHECK(embedded.count == 3 && embedded.data[3] == '\0');
	TESTER_CHECK(embedded == String_View(bytes, 3));
	TESTER_CHECK(embedded.data == string_interner_intern(interner, bytes, U64(3)).data);
	TESTER_CHECK(embedded.data != string_interner_intern(interner, bytes).data);
	bytes[2] = 'c';
	TESTER_CHECK(embedded.data[2] == 'b');
	TESTER_CHECK(embedded.data != string_interner_intern(interner, view_from(bytes)).data);

	String_View empty = string_interner_intern(interner, String_View {});
	TESTER_CHECK(empty.count == 0 && empty.data != nullptr && empty.data[0] == '\0');
	TESTER_CHECK(empty.data == string_interner_intern(interner, "").data);
	TESTER_CHECK(empty.data == string_interner_intern(interner, String {}).data);

	for (U64 i = 0; i < 256; ++i)
		string_interner_intern(interner, format("{}", i, memory::temp_allocator()));
	TESTER_CHECK(text.data == string_interner_intern(interner, "STRING").data);
	TESTER_CHECK(embedded == String_View("a\0b", 3));
}

TESTER_TEST("[CONTAINERS]: View")
{
	// ("view_from pointer + count")
	{
		I32 values[] = {10, 20, 30};
		auto view = view_from(values, 3);
		TESTER_CHECK(view.data == values);
		TESTER_CHECK(view.count == 3);
	}

	// ("view_from two pointers")
	{
		I32 values[] = {1, 2, 3, 4, 5};
		auto view = view_from(values, values + 5);
		TESTER_CHECK(view.data == values);
		TESTER_CHECK(view.count == 5);
	}

	// ("view_from C array")
	{
		I32 values[4] = {7, 8, 9, 10};
		auto view = view_from(values);
		TESTER_CHECK(view.data == values);
		TESTER_CHECK(view.count == 4);

		char chars[3] = {'a', 'b', 'c'};
		auto char_view = view_from(chars);
		TESTER_CHECK(char_view.data == chars);
		TESTER_CHECK(char_view.count == 3);
		char_view[0] = 'x';
		TESTER_CHECK(chars[0] == 'x');
	}

	// ("mutable to const")
	{
		I32 values[2] = {1, 2};
		View<I32> mutable_view = view_from(values);
		View<const I32> const_view = mutable_view;
		TESTER_CHECK(const_view.data == values);
		TESTER_CHECK(const_view.count == 2);
	}

	// ("single value")
	{
		constexpr auto check = [](Tester_Test *self, View<const I32> view) {
			TESTER_CHECK(view.count == 1);
			TESTER_CHECK(view[0] == 9);
		};

		I32 value = 42;
		auto view = view_from(value);
		TESTER_CHECK(view.data == &value);
		TESTER_CHECK(view.count == 1);
		view[0] = 7;
		TESTER_CHECK(value == 7);

		check(self, (I32)9);
	}

	// ("view_from Array")
	{
		auto array = array_init_from<I32>({1, 2, 3});
		DEFER(array_deinit(array));

		auto view = view_from(array);
		TESTER_CHECK(view.data == array.data);
		TESTER_CHECK(view.count == array.count);
	}

	// ("view_from Stack_Array")
	{
		Stack_Array<I32, 3> array{{1, 2, 3}};
		auto view = view_from(array);
		TESTER_CHECK(view.data == array.data);
		TESTER_CHECK(view.count == 3);
	}

	// ("view_from c-string")
	{
		String_View view = view_from("hello");
		TESTER_CHECK(view.count == 5);
		TESTER_CHECK(view[0] == 'h');
		TESTER_CHECK(view[4] == 'o');

		const char *c_string = "world";
		String_View c_string_view = view_from(c_string);
		TESTER_CHECK(c_string_view.count == 5);
		TESTER_CHECK(c_string_view[0] == 'w');
		TESTER_CHECK(c_string_view[4] == 'd');

		const char *null_c_string = nullptr;
		TESTER_CHECK(view_is_empty(view_from(null_c_string)));
		TESTER_CHECK(view_is_empty(view_from(nullptr)));
	}

	// ("character view equality")
	{
		TESTER_CHECK(view_from("hello") == view_from("hello"));
		TESTER_CHECK(view_from("hello") != view_from("world"));
		TESTER_CHECK(view_from("hello") != view_from("hell"));
		TESTER_CHECK(view_from("") == view_from(""));

		const char *hello = "hello";
		const char *world = "world";
		TESTER_CHECK(view_from("hello") == hello);
		TESTER_CHECK(hello == view_from("hello"));
		TESTER_CHECK(view_from("hello") != world);
		TESTER_CHECK(world != view_from("hello"));
		TESTER_CHECK(view_from("hello") != "hell");
		TESTER_CHECK(view_from("hello") != "hello!");
		TESTER_CHECK("hell" != view_from("hello"));
		TESTER_CHECK("hello!" != view_from("hello"));
		TESTER_CHECK(view_from("") == nullptr);
		TESTER_CHECK(nullptr == view_from(""));
	}

	// ("initializer list")
	{
		constexpr auto check = [](Tester_Test *self, View<const I32> view) {
			TESTER_CHECK(view.count == 4);
			TESTER_CHECK(view[0] == 1);
			TESTER_CHECK(view[3] == 4);
		};

		check(self, {1, 2, 3, 4});
		check(self, view_from({1, 2, 3, 4}));
	}

	// ("operator[]")
	{
		I32 values[] = {10, 20, 30};
		auto view = view_from(values, 3);
		TESTER_CHECK(view[0] == 10);
		TESTER_CHECK(view[1] == 20);
		TESTER_CHECK(view[2] == 30);
	}

	// ("mutation through view")
	{
		I32 values[] = {1, 2, 3};
		auto view = view_from(values, 3);
		view[0] = 99;
		TESTER_CHECK(values[0] == 99);
	}

	// ("view_is_empty")
	{
		I32 values[] = {1};
		TESTER_CHECK(view_is_empty(view_from((I32 *)nullptr, (U64)0)) == true);
		TESTER_CHECK(view_is_empty(view_from(values, 1)) == false);
	}

	// ("view_front / view_back")
	{
		I32 values[] = {10, 20, 30};
		auto view = view_from(values, 3);
		TESTER_CHECK(view_front(view) == 10);
		TESTER_CHECK(view_back(view) == 30);

		view_front(view) = 99;
		view_back(view) = 77;
		TESTER_CHECK(values[0] == 99);
		TESTER_CHECK(values[2] == 77);
	}

	// ("range-based for")
	{
		I32 values[] = {1, 2, 3, 4, 5};
		auto view = view_from(values, 5);
		I32 sum = 0;
		for (I32 v : view)
			sum += v;
		TESTER_CHECK(sum == 15);
	}
}

TESTER_TEST("[CONTAINERS]: Ring_Buffer")
{
	// ("init")
	{
		auto rb = ring_buffer_init<I32>();
		DEFER(ring_buffer_deinit(rb));

		TESTER_CHECK(rb.data     == nullptr);
		TESTER_CHECK(rb.count    == 0);
		TESTER_CHECK(rb.capacity == 0);
		TESTER_CHECK(rb.head     == 0);
		TESTER_CHECK(rb.allocator != nullptr);
	}

	// ("push_back / front / back")
	{
		auto rb = ring_buffer_init<I32>();
		DEFER(ring_buffer_deinit(rb));

		ring_buffer_push_back(rb, 1);
		ring_buffer_push_back(rb, 2);
		ring_buffer_push_back(rb, 3);

		TESTER_CHECK(rb.count == 3);
		TESTER_CHECK(ring_buffer_front(rb) == 1);
		TESTER_CHECK(ring_buffer_back(rb)  == 3);
		TESTER_CHECK(rb[0] == 1);
		TESTER_CHECK(rb[1] == 2);
		TESTER_CHECK(rb[2] == 3);
	}

	// ("push_front / front / back")
	{
		auto rb = ring_buffer_init<I32>();
		DEFER(ring_buffer_deinit(rb));

		ring_buffer_push_front(rb, 3);
		ring_buffer_push_front(rb, 2);
		ring_buffer_push_front(rb, 1);

		TESTER_CHECK(rb.count == 3);
		TESTER_CHECK(ring_buffer_front(rb) == 1);
		TESTER_CHECK(ring_buffer_back(rb)  == 3);
		TESTER_CHECK(rb[0] == 1);
		TESTER_CHECK(rb[1] == 2);
		TESTER_CHECK(rb[2] == 3);
	}

	// ("pop_front — FIFO behaviour")
	{
		auto rb = ring_buffer_init<I32>();
		DEFER(ring_buffer_deinit(rb));

		ring_buffer_push_back(rb, 10);
		ring_buffer_push_back(rb, 20);
		ring_buffer_push_back(rb, 30);

		TESTER_CHECK(ring_buffer_front(rb) == 10);
		ring_buffer_pop_front(rb);
		TESTER_CHECK(rb.count == 2);
		TESTER_CHECK(ring_buffer_front(rb) == 20);
		ring_buffer_pop_front(rb);
		TESTER_CHECK(ring_buffer_front(rb) == 30);
		ring_buffer_pop_front(rb);
		TESTER_CHECK(rb.count == 0);
	}

	// ("pop_back — stack behaviour")
	{
		auto rb = ring_buffer_init<I32>();
		DEFER(ring_buffer_deinit(rb));

		ring_buffer_push_back(rb, 10);
		ring_buffer_push_back(rb, 20);
		ring_buffer_push_back(rb, 30);

		TESTER_CHECK(ring_buffer_back(rb) == 30);
		ring_buffer_pop_back(rb);
		TESTER_CHECK(rb.count == 2);
		TESTER_CHECK(ring_buffer_back(rb) == 20);
	}

	// ("wrap-around: head advances past end, tail wraps")
	{
		auto rb = ring_buffer_init<I32>();
		DEFER(ring_buffer_deinit(rb));

		// fill to 8 (initial growth)
		for (I32 i = 0; i < 8; ++i)
			ring_buffer_push_back(rb, i);

		// drain 4 from front → head=4
		for (I32 i = 0; i < 4; ++i)
			ring_buffer_pop_front(rb);

		TESTER_CHECK(rb.count == 4);
		TESTER_CHECK(rb.head  == 4);

		// push 4 more → tail wraps past end
		for (I32 i = 8; i < 12; ++i)
			ring_buffer_push_back(rb, i);

		TESTER_CHECK(rb.count == 8);
		// logical order must be 4,5,6,7,8,9,10,11
		for (U64 i = 0; i < rb.count; ++i)
			TESTER_CHECK(rb[i] == I32(i + 4));
	}

	// ("reserve: linearizes wrapped buffer correctly")
	{
		auto rb = ring_buffer_init<I32>();
		DEFER(ring_buffer_deinit(rb));

		for (I32 i = 0; i < 8; ++i)
			ring_buffer_push_back(rb, i);

		// advance head to create a wrap condition on next pushes
		for (I32 i = 0; i < 4; ++i)
			ring_buffer_pop_front(rb);
		for (I32 i = 8; i < 12; ++i)
			ring_buffer_push_back(rb, i);  // wraps tail past index 0

		// now force a grow (buffer is full at 8)
		ring_buffer_push_back(rb, 12);

		// after grow, head must be 0 and logical order preserved
		TESTER_CHECK(rb.head == 0);
		TESTER_CHECK(rb.count == 9);
		for (U64 i = 0; i < rb.count; ++i)
			TESTER_CHECK(rb[i] == I32(i + 4));
	}

	// ("is_empty / clear")
	{
		auto rb = ring_buffer_init<I32>();
		DEFER(ring_buffer_deinit(rb));

		TESTER_CHECK(ring_buffer_is_empty(rb) == true);
		ring_buffer_push_back(rb, 1);
		TESTER_CHECK(ring_buffer_is_empty(rb) == false);
		ring_buffer_clear(rb);
		TESTER_CHECK(rb.count == 0);
		TESTER_CHECK(rb.head  == 0);
		TESTER_CHECK(ring_buffer_is_empty(rb) == true);
	}

	// ("copy")
	{
		auto rb1 = ring_buffer_init<I32>();
		DEFER(ring_buffer_deinit(rb1));

		for (I32 i = 0; i < 5; ++i)
			ring_buffer_push_back(rb1, i);

		auto rb2 = ring_buffer_copy(rb1);
		DEFER(ring_buffer_deinit(rb2));

		TESTER_CHECK(rb2.count == rb1.count);
		TESTER_CHECK(rb2.head  == 0);  // copy is always linearized
		for (U64 i = 0; i < rb2.count; ++i)
			TESTER_CHECK(rb2[i] == rb1[i]);
	}
}