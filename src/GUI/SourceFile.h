#pragma once

#include "../Common/Util.h"

class TextEditor;

class SourceFile
{
public:

	explicit SourceFile(const std::string& _path);

	~SourceFile(void) = default;

	SourceFile(const SourceFile& _other) = default; // default copy constructor.

	SourceFile& operator=(const SourceFile& _other) = default; // default copy operator.

	SourceFile(SourceFile&& _other) = default; // default move constructor

	SourceFile& operator=(SourceFile&& _other) = default; // default move operator

	bool load(void);
	
	void updateSyntaxHighlighting(bool _enable);

	bool changed(void);

	void setActive(bool _value);

	bool* getActivePtr(void);

	bool isActive(void);

	bool isValid(void);

	void setIgnoreChanges(void);

	const std::string& getData(void);

	size_t getDataSize(void);

	const char* getFilePath(void);

	const char* getFileName(void);

	const char* getFileNameUnique(void);

	size_t getFileSize(void);

	const char* getEncoding(void);

	TextEditor* getTextEditor(void);

protected:

	bool resolvePath(void);

	std::shared_ptr<bool> active;

	std::shared_ptr<TextEditor> editor;

	std::string orig_path;

	std::string curr_path;

	std::string file_name;

	std::string file_name_unique;

	std::string buffer;

	uint64_t writetime;

	size_t file_sz;

	EncodingType encoding;

	SourceLang lang;

	bool ignore_change;

	bool valid;
};