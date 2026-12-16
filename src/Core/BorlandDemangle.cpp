#include "../Common/pch.h"
//
#include "BorlandDemangle.h"

namespace
{
	class Parser
	{
	public:
		Parser(
			const std::string& _input,
			const BorlandDemangle::Limits& _limits,
			size_t _nesting = 0)
			: input(_input), limits(_limits), nesting(_nesting)
		{
		}

		bool parse(std::string& _result)
		{
			if (input.empty() ||
				input.front() != '@' ||
				input.size() > limits.max_input ||
				nesting >= limits.max_depth) {
				return false;
			}

			if (parseCompilerGenerated(_result)) {
				return validOutput(_result);
			}

			size_t signature = std::string::npos;
			bool in_template = false;

			for (size_t index = 1; index < input.size(); index++)
			{
				if (input[index] == '%') {
					in_template = !in_template;
				}
				else if (input[index] == '$' && !in_template)
				{
					auto cursor = index + 1;
					while (cursor < input.size())
					{
						auto qualifier = static_cast<char>(tolower(static_cast<unsigned char>(input[cursor])));
						if (qualifier != 'x' && qualifier != 'w') {
							break;
						}
						cursor++;
					}

					if (cursor < input.size() &&
						tolower(static_cast<unsigned char>(input[cursor])) == 'q')
					{
						signature = index;
						break;
					}
				}
			}

			auto name_end = signature == std::string::npos ? input.size() : signature;
			std::string return_type;

			if (!parseName(1, name_end, _result, return_type)) {
				return false;
			}

			if (signature == std::string::npos) {
				return validOutput(_result);
			}

			position = signature + 1;
			std::string member_suffix;
			std::string call_prefix;
			bool is_const = false;
			bool is_volatile = false;

			while (true)
			{
				auto qualifier = static_cast<char>(tolower(static_cast<unsigned char>(peek())));
				if (qualifier == 'x') {
					is_const = true;
					position++;
				}
				else if (qualifier == 'w') {
					is_volatile = true;
					position++;
				}
				else {
					break;
				}
			}

			const bool uppercase_pascal = peek() == 'Q';
			if (!consume('q')) {
				return false;
			}

			if (is_const) {
				member_suffix += " const";
			}
			if (is_volatile) {
				member_suffix += " volatile";
			}

			if (uppercase_pascal) {
				call_prefix = "__pascal ";
			}
			else if (consume('q'))
			{
				switch (tolower(static_cast<unsigned char>(peek())))
				{
				case 's':
					call_prefix = "__stdcall ";
					position++;
					break;
				case 'r':
					call_prefix = "__fastcall ";
					position++;
					break;
				case 'p':
					call_prefix = "__pascal ";
					position++;
					break;
				case 'c':
					position++;
					break;
				default:
					return false;
				}
			}

			std::vector<std::string> parameters;
			if (!parseParameterList(parameters, true, 0)) {
				return false;
			}

			// The classic toolchain encodes the implicit copy-constructor
			// parameter as a const reference but displays it without "const".
			if (is_constructor &&
				parameters.size() == 1 &&
				parameters.front().compare(0, 6, "const ") == 0 &&
				parameters.front().back() == '&') {
				parameters.front().erase(0, 6);
			}

			if (!return_type.empty()) {
				_result = return_type + " " + _result;
			}

			_result = call_prefix + _result + "(" + join(parameters, ", ") + ")" + member_suffix;

			return position == input.size() && validOutput(_result);
		}

	private:
		char peek(size_t _offset = 0) const
		{
			if (position + _offset >= input.size()) {
				return '\0';
			}

			return input[position + _offset];
		}

		bool consume(char _value)
		{
			if (tolower(static_cast<unsigned char>(peek())) !=
				tolower(static_cast<unsigned char>(_value))) {
				return false;
			}

			position++;
			return true;
		}

		bool validOutput(const std::string& _value) const
		{
			return !_value.empty() && _value.size() <= limits.max_output;
		}

		static std::string join(const std::vector<std::string>& _items, const char* _separator)
		{
			std::string result;

			for (const auto& item : _items)
			{
				if (!result.empty()) {
					result += _separator;
				}

				result += item;
			}

			return result;
		}

		static std::string qualifiedName(std::string _value)
		{
			size_t position = 0;

			while ((position = _value.find('@', position)) != std::string::npos)
			{
				_value.replace(position, 1, "::");
				position += 2;
			}

			return _value;
		}

		bool parseCompilerGenerated(std::string& _result)
		{
			static const std::pair<const char*, const char*> prefixes[] = {
				{ "@_$DCA$@", "__odtbl__ " },
				{ "@_$DCC$@", "__odtbl__ " },
				{ "@_$ECTB$@", "__ectbl__ " },
				{ "@_$ECTD$@", "__ectbl__ " },
			};

			for (const auto& prefix : prefixes)
			{
				auto length = strlen(prefix.first);
				if (input.compare(0, length, prefix.first) != 0) {
					continue;
				}

				std::string nested;
				Parser parser("@" + input.substr(length), limits, nesting + 1);

				if (!parser.parse(nested)) {
					return false;
				}

				_result = prefix.second + nested;
				return true;
			}

			if (input.compare(0, 5, "@$xt$") == 0)
			{
				position = 5;
				std::string type;

				if (!parseType(type, 0) || position != input.size()) {
					return false;
				}

				_result = "__tpdsc__ " + type;
				return true;
			}

			return false;
		}

		bool parseName(size_t _begin, size_t _end, std::string& _result, std::string& _return_type)
		{
			std::vector<std::string> components;
			size_t begin = _begin;
			bool in_template = false;

			for (size_t index = _begin; index <= _end; index++)
			{
				if (index < _end && input[index] == '%') {
					in_template = !in_template;
				}

				if (index != _end && (input[index] != '@' || in_template)) {
					continue;
				}

				if (index == begin) {
					return false;
				}

				auto encoded = input.substr(begin, index - begin);
				std::string component;

				if (!parseNameComponent(encoded, components, component, _return_type)) {
					return false;
				}

				components.push_back(std::move(component));
				begin = index + 1;

				if (components.size() > limits.max_depth) {
					return false;
				}
			}

			if (in_template || components.empty()) {
				return false;
			}

			_result = join(components, "::");
			return true;
		}

		bool parseNameComponent(
			const std::string& _encoded,
			const std::vector<std::string>& _components,
			std::string& _result,
			std::string& _return_type)
		{
			if (_encoded.front() == '%')
			{
				if (_encoded.size() < 3 || _encoded.back() != '%') {
					return false;
				}

				auto body = _encoded.substr(1, _encoded.size() - 2);
				auto separator = body.find('$');

				if (separator == std::string::npos || separator == 0) {
					return false;
				}

				auto template_name = body.substr(0, separator);
				auto encoded_arguments = body.substr(separator + 1);
				bool function_template = !encoded_arguments.empty() && encoded_arguments.back() == '$';

				if (function_template) {
					encoded_arguments.pop_back();
				}

				Parser arguments(encoded_arguments, limits);
				arguments.position = 0;
				std::vector<std::string> values;

				if (function_template)
				{
					if (!arguments.parseType(_return_type, 0)) {
						return false;
					}
				}

				while (arguments.position < arguments.input.size())
				{
					if (arguments.consume('$'))
					{
						std::string ignored_type;
						if (!arguments.parseType(ignored_type, 0)) {
							return false;
						}

						auto value_begin = arguments.position;
						while (isdigit(static_cast<unsigned char>(arguments.peek()))) {
							arguments.position++;
						}

						if (arguments.position == value_begin) {
							return false;
						}

						values.push_back(arguments.input.substr(value_begin, arguments.position - value_begin));
					}
					else
					{
						std::string value;
						if (!arguments.parseType(value, 0)) {
							return false;
						}
						values.push_back(std::move(value));
					}

					if (values.size() > limits.max_parameters) {
						return false;
					}
				}

				_result = template_name + "<" + join(values, ", ") + ">";
				return true;
			}

			if (_encoded.compare(0, 5, "$bctr") == 0)
			{
				if (_components.empty()) {
					return false;
				}

				is_constructor = true;
				_result = _components.back();
				return true;
			}

			if (_encoded.compare(0, 5, "$bdtr") == 0)
			{
				if (_components.empty()) {
					return false;
				}

				_result = "~" + _components.back();
				return true;
			}

			if (_encoded.compare(0, 2, "$o") == 0)
			{
				std::string type;
				Parser parser(_encoded.substr(2), limits);
				parser.position = 0;

				if (!parser.parseType(type, 0) || parser.position != parser.input.size()) {
					return false;
				}

				_result = "operator " + type;
				return true;
			}

			static const std::pair<const char*, const char*> operators[] = {
				{ "$badd", "operator +" },
				{ "$bsub", "operator -" },
				{ "$bmul", "operator *" },
				{ "$bdiv", "operator /" },
				{ "$bmod", "operator %" },
				{ "$bxor", "operator ^" },
				{ "$band", "operator &" },
				{ "$bor", "operator |" },
				{ "$bnot", "operator ~" },
				{ "$basg", "operator =" },
				{ "$blsh", "operator <<" },
				{ "$brsh", "operator >>" },
				{ "$beql", "operator ==" },
				{ "$bneq", "operator !=" },
				{ "$blss", "operator <" },
				{ "$bgtr", "operator >" },
				{ "$bleq", "operator <=" },
				{ "$bgeq", "operator >=" },
				{ "$bsubs", "operator []" },
				{ "$bcall", "operator ()" },
				{ "$bnew", "operator new" },
				{ "$bdele", "operator delete" },
			};

			for (const auto& item : operators)
			{
				if (_encoded == item.first)
				{
					_result = item.second;
					return true;
				}
			}

			if (_encoded.find('$') != std::string::npos) {
				return false;
			}

			_result = _encoded;
			return true;
		}

		bool parseParameterList(std::vector<std::string>& _parameters, bool _allow_return, size_t _depth)
		{
			if (consume('v'))
			{
				if (!_allow_return) {
					// The pointer parser consumes the separator and return type.
					return peek() == '$';
				}
			}
			else
			{
				size_t output_size = 0;
				while (position < input.size() && peek() != '$')
				{
					std::string parameter;
					if (!parseType(parameter, _depth) ||
						parameter.size() > limits.max_output - output_size ||
						_parameters.size() >= limits.max_parameters) {
						return false;
					}

					output_size += parameter.size();
					_parameters.push_back(parameter);
					type_history.push_back(parameter);
				}
			}

			if (_allow_return && consume('$'))
			{
				std::string ignored_return;
				if (!parseType(ignored_return, _depth)) {
					return false;
				}
			}

			return true;
		}

		bool parseType(std::string& _result, size_t _depth)
		{
			if (_depth >= limits.max_depth || position >= input.size()) {
				return false;
			}

			if (isdigit(static_cast<unsigned char>(peek())))
			{
				size_t length = 0;
				if (!parseNumber(length) || length == 0 || length > input.size() - position) {
					return false;
				}

				_result = qualifiedName(input.substr(position, length));
				position += length;
				return true;
			}

			auto code = static_cast<char>(tolower(static_cast<unsigned char>(peek())));
			position++;

			switch (code)
			{
			case 'v': _result = "void"; return true;
			case 'o': _result = "bool"; return true;
			case 'c': _result = "char"; return true;
			case 's': _result = "short"; return true;
			case 'i': _result = "int"; return true;
			case 'l': _result = "long"; return true;
			case 'f': _result = "float"; return true;
			case 'd': _result = "double"; return true;
			case 'g': _result = "long double"; return true;
			case 'e': _result = "..."; return true;
			case 'u':
			{
				std::string type;
				if (!parseType(type, _depth + 1)) {
					return false;
				}
				_result = "unsigned " + type;
				return true;
			}
			case 'x':
			{
				std::string type;
				if (!parseType(type, _depth + 1)) {
					return false;
				}

				if (!type.empty() && type.back() == '*') {
					_result = type + " const";
				}
				else {
					_result = "const " + type;
				}
				return true;
			}
			case 'w':
			{
				std::string type;
				if (!parseType(type, _depth + 1)) {
					return false;
				}

				if (!type.empty() && type.back() == '*') {
					_result = type + " volatile";
				}
				else if (type.compare(0, 6, "const ") == 0) {
					_result = "const volatile " + type.substr(6);
				}
				else {
					_result = "volatile " + type;
				}
				return true;
			}
			case 'p':
			{
				if (peek() == 'q' || peek() == 'Q') {
					return parseFunctionPointer(_result, _depth + 1);
				}

				std::string type;
				if (!parseType(type, _depth + 1)) {
					return false;
				}
				_result = type + " *";
				return true;
			}
			case 'r':
			{
				std::string type;
				if (!parseType(type, _depth + 1)) {
					return false;
				}
				_result = type + "&";
				return true;
			}
			case 'a':
			{
				size_t count = 0;
				if (!parseNumber(count) || !consume('$')) {
					return false;
				}

				std::string type;
				if (!parseType(type, _depth + 1)) {
					return false;
				}
				_result = type + "[" + std::to_string(count) + "]";
				return true;
			}
			case 't':
			{
				size_t index = 0;
				if (!parseNumber(index) || index == 0 || index > type_history.size()) {
					return false;
				}
				_result = type_history[index - 1];
				return true;
			}
			case 'm':
				return parseMemberPointer(_result, _depth + 1);
			default:
				return false;
			}
		}

		bool parseFunctionPointer(std::string& _result, size_t _depth)
		{
			if (_depth >= limits.max_depth || !consume('q')) {
				return false;
			}

			std::vector<std::string> parameters;
			if (!parseParameterList(parameters, false, _depth + 1) || !consume('$')) {
				return false;
			}

			std::string return_type;
			if (!parseType(return_type, _depth + 1)) {
				return false;
			}

			_result = return_type + " (*)(" + join(parameters, ", ") + ")";
			return true;
		}

		bool parseMemberPointer(std::string& _result, size_t _depth)
		{
			if (_depth >= limits.max_depth) {
				return false;
			}

			std::string owner;
			if (!parseType(owner, _depth + 1) || !consume('q')) {
				return false;
			}

			std::vector<std::string> parameters;
			if (!parseParameterList(parameters, false, _depth + 1) || !consume('$')) {
				return false;
			}

			std::string return_type;
			if (!parseType(return_type, _depth + 1)) {
				return false;
			}

			_result = return_type + " (" + owner + "::*)(" + join(parameters, ", ") + ")";
			return true;
		}

		bool parseNumber(size_t& _result)
		{
			if (!isdigit(static_cast<unsigned char>(peek()))) {
				return false;
			}

			_result = 0;
			while (isdigit(static_cast<unsigned char>(peek())))
			{
				auto digit = static_cast<size_t>(peek() - '0');
				if (digit > limits.max_input ||
					_result > (limits.max_input - digit) / 10) {
					return false;
				}

				_result = (_result * 10) + digit;
				position++;
			}

			return true;
		}

		const std::string input;
		const BorlandDemangle::Limits& limits;
		size_t nesting = 0;
		size_t position = 0;
		std::vector<std::string> type_history;
		bool is_constructor = false;
	};
}

bool BorlandDemangle::demangle(const std::string& _mangled, std::string& _result, const Limits& _limits)
{
	_result.clear();

	Parser parser(_mangled, _limits);
	std::string result;

	if (!parser.parse(result)) {
		return false;
	}

	_result = std::move(result);
	return true;
}
