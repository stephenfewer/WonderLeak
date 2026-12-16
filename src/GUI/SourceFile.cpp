#include "../Common/pch.h"
#include "SourceFile.h"
#include "../Common/Hash.h"
#include "../Common/Util.h"
#include "../Core/Settings.h"
#include "../Core/Symbols.h"
#include "../../lib/ImGuiColorTextEdit/TextEditor.h"

SourceFile::SourceFile(const std::string& _path)
	: orig_path(_path),
	file_sz(0),
	valid(false),
	writetime(0),
	ignore_change(false),
	encoding(EncodingType::utf8),
	active(std::make_shared<bool>(true)),
	editor(nullptr),
	lang(SourceLang::slUnknown) { }

bool SourceFile::resolvePath(void)
{
	auto success = false;

	do
	{
		if (this->orig_path.empty()) {
			break;
		}

		// create a copy of the orig_path and resolve it into maybe a different path if needed.
		this->curr_path = this->orig_path;

		if (!Symbols::srcFileResolve(this->curr_path, this->lang)) {
			break;
		}

		auto pos = this->curr_path.find_last_of('\\');
		if (pos == std::string::npos) {
			this->file_name = this->curr_path;
		}
		else {
			this->file_name = this->curr_path.substr(pos + 1);
		}

		// we append a ##PATH_HASH for ImGui, so two files with the same name (but different path)
		// we display in different windows.
		this->file_name_unique = this->file_name + Util::string_format("##%" PRIx64, Hash::hash64(this->curr_path));

		success = true;

	} while (0);

	return success;
}

bool SourceFile::load(void)
{
	this->valid = this->resolvePath();
	if (!this->valid) {
		this->editor.reset();
		return false;
	}

	this->valid = Util::readTextFile(this->curr_path, this->buffer, &this->file_sz, &this->writetime, &this->encoding);

	DEBUGBREAK_ASSERT((this->valid == false) || (!this->buffer.empty()));

	if (this->valid)
	{
		this->editor = std::make_shared<TextEditor>();

		// Note: Currently only C++ has a fast lang parser (the others are regex) so we should  update that also (C/C++/C#)
		switch (this->lang) 
		{
		case SourceLang::slCPlusPlus:
			this->editor->SetLanguageDefinition(TextEditor::LanguageDefinition::CPlusPlus());
			break;
		default:
			break;
		}

		// SetText grows each glyph array in fixed steps, copying long lines
		// repeatedly. SetTextLines reserves each line once. Preserve the same
		// CR handling and the empty final line after a trailing newline.
		std::vector<std::string> lines(1);
		for (char ch : this->buffer)
		{
			if (ch == '\n') {
				lines.emplace_back();
			}
			else if (ch != '\r') {
				lines.back() += ch;
			}
		}
		this->editor->SetTextLines(lines);

		// We set this to true and do our own BeginChild with only the ImGuiWindowFlags_HorizontalScrollbar flag set.
		// We also can SetScrollY withought having to BeginChild/EndChild a second time.
		this->editor->SetImGuiChildIgnored(true);
		
		// Note: on massive files, initial ColorizeInternal is slow, so we have a UI options to disable syntax highlighting.
		this->updateSyntaxHighlighting(Settings::get().getUIThemeSyntaxHighlight());

		this->editor->SetShowWhitespaces(false);

		this->editor->SetReadOnly(true);
	}
	else {
		this->editor.reset();
	}

	return this->valid;
}

void SourceFile::updateSyntaxHighlighting(bool _enable)
{
	if (this->editor != nullptr) {
		this->editor->SetColorizerEnable(_enable && this->file_sz < 1024 * 1024 && this->lang != SourceLang::slUnknown);
	}
}

bool SourceFile::changed(void)
{
	if (this->ignore_change) {
		return false;
	}

	uint64_t curr_writetime = 0;

	if (!Util::getFileLastWriteTime(this->curr_path, curr_writetime)) {
		return false;
	}

	return (curr_writetime != writetime);
}

void SourceFile::setActive(bool _value)
{
	DEBUGBREAK_ASSERT(this->active.get() != nullptr);

	*this->active = _value;
}

bool* SourceFile::getActivePtr(void)
{
	DEBUGBREAK_ASSERT(this->active.get() != nullptr);

	return this->active.get();
}

bool SourceFile::isActive(void)
{
	DEBUGBREAK_ASSERT(this->active.get() != nullptr);

	return *this->active;
}

bool SourceFile::isValid(void) {
	return this->valid;
}

void SourceFile::setIgnoreChanges(void) {
	this->ignore_change = true;
}

const std::string& SourceFile::getData(void) {
	return this->buffer;
}

size_t SourceFile::getDataSize(void) {
	return this->buffer.size();
}

const char* SourceFile::getFilePath(void)
{
	DEBUGBREAK_ASSERT(!this->curr_path.empty());

	return this->curr_path.c_str();
}

const char* SourceFile::getFileName(void)
{
	DEBUGBREAK_ASSERT(!this->file_name.empty());

	return this->file_name.c_str();
}

const char* SourceFile::getFileNameUnique(void)
{
	DEBUGBREAK_ASSERT(!this->file_name_unique.empty());

	return this->file_name_unique.c_str();
}

size_t SourceFile::getFileSize(void)
{
	return this->file_sz;
}

const char* SourceFile::getEncoding(void)
{
	switch (this->encoding)
	{
	case EncodingType::utf8:return "UTF8";
	case EncodingType::utf8_bom3:return "UTF8-BOM";
	case EncodingType::utf16le_bom2:return "UTF16LE-BOM";
	case EncodingType::utf16be_bom2:return "UTF16BE-BOM";
	case EncodingType::utf32le_bom4:return "UTF32LE-BOM";
	case EncodingType::utf32be_bom4:return "UTF32BE-BOM";
	default:break;
	}
	return "";
}

TextEditor* SourceFile::getTextEditor(void)
{
	return this->editor.get();
}
