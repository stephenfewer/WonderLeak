#pragma once

class Range
{
public:

	Range(void) : a(0), b(0) { }

	explicit Range(uint64_t _a) : a(_a), b(_a) { }

	Range(uint64_t _a, uint64_t _b) : a(_a), b(_b) { }

	Range(const Range& _other) = default; // default copy constructor.

	Range& operator=(const Range& _other) = default; // default copy operator.

	Range(Range&& _other) = default; // default move constructor.

	Range& operator=(Range&& _other) = default; // default move operator.

	bool operator < (const Range& rhs) const
	{
		return ((a < rhs.a) && (b < rhs.b));
	}

	bool operator==(const Range& _other) const
	{
		if (this->a != _other.a) { return false; }

		if (this->b != _other.b) { return false; }

		return true;
	}

	bool operator!=(const Range& _other) const
	{
		return !this->operator==(_other);
	}

	uint64_t getA(void) const { return this->a; }

	uint64_t getB(void) const { return this->b; }

#if defined(WONDERLEAK_CORE)
	NLOHMANN_DEFINE_TYPE_INTRUSIVE(Range, a, b);
#endif

private:

	uint64_t a;

	uint64_t b;
};