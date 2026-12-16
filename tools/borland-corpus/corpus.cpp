// Borland symbol test cases.
//
// This file is compiled only with separately installed C++Builder tools. It is
// not part of the WonderLeak build and has no dependency on proprietary
// headers or runtime libraries.

namespace wl_corpus
{
	namespace nested
	{
		void free_function(void)
		{
		}

		int overloaded(int value)
		{
			return value;
		}

		double overloaded(double value)
		{
			return value;
		}
	}

	class Widget
	{
	public:
		class Inner
		{
		public:
			int method(short value);
		};

		Widget();
		Widget(const Widget&);
		~Widget();

		int method(int value);
		int const_method(const char* value) const;
		int volatile_method(long value) volatile;
		int cv_method() const volatile;
		int operator +(int value) const;
		int operator [](unsigned value);
		operator bool() const;
		operator int() const;
		operator double() const;
	};

	Widget::Widget()
	{
	}

	Widget::Widget(const Widget&)
	{
	}

	Widget::~Widget()
	{
	}

	int Widget::method(int value)
	{
		return value;
	}

	int Widget::const_method(const char*) const
	{
		return 0;
	}

	int Widget::volatile_method(long value) volatile
	{
		return static_cast<int>(value);
	}

	int Widget::cv_method() const volatile
	{
		return 0;
	}

	int Widget::operator +(int value) const
	{
		return value;
	}

	int Widget::operator [](unsigned value)
	{
		return static_cast<int>(value);
	}

	Widget::operator bool() const
	{
		return true;
	}

	Widget::operator int() const
	{
		return 1;
	}

	Widget::operator double() const
	{
		return 1.0;
	}

	int Widget::Inner::method(short value)
	{
		return value;
	}

	template <typename T>
	class Box
	{
	public:
		T get(const T& value);
	};

	template <typename T>
	T Box<T>::get(const T& value)
	{
		return value;
	}

	template class Box<int>;
	template class Box<Widget*>;

	template <typename T, int N>
	T array_item(T (&values)[N], int index)
	{
		return values[index];
	}

	template int array_item<int, 4>(int (&)[4], int);

	typedef int (*FunctionPointer)(const char*, unsigned long);
	typedef int (Widget::*MemberPointer)(int);

	void pointers(
		int* pointer_value,
		const int* pointer_to_const,
		int* const const_pointer,
		int& reference,
		const int& const_reference,
		int values[4],
		FunctionPointer function_pointer,
		MemberPointer member_pointer)
	{
		(void)pointer_value;
		(void)pointer_to_const;
		(void)const_pointer;
		(void)reference;
		(void)const_reference;
		(void)values;
		(void)function_pointer;
		(void)member_pointer;
	}

	void __cdecl call_cdecl(int)
	{
	}

	void __stdcall call_stdcall(int)
	{
	}

	void __fastcall call_fastcall(int)
	{
	}

#if defined(__BORLANDC__) && !defined(__clang__)
	void __pascal call_pascal(int)
	{
	}
#endif

	namespace
	{
		class AnonymousType
		{
		public:
			void method();
		};

		AnonymousType anonymous_instance;

		void AnonymousType::method()
		{
		}

		void call_anonymous()
		{
			anonymous_instance.method();
		}
	}

	void exercise_anonymous()
	{
		call_anonymous();
	}
}
