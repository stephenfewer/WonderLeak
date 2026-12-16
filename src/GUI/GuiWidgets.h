#pragma once

#include "imgui.h"
#include "../Core/SnapshotFilter.h"

namespace ImGui
{
	void HelpMarker(const char* _text);
	void HelpMarker(const char* _fmt, ...);
	void AddColumnProportionBar(float _proportion, const char* _text_begin, const char* _text_end = nullptr);
	void BeginWindowPopupAndHover(std::function<void()> _popup_callback, std::function<void()> _hover_callback);
	void BeginItemPopupAndHover(std::function<void()> _popup_callback, std::function<void()> _hover_callback);
}

namespace Gui
{
	void addFilter(SnapshotFilter& _filter, const FilterItem& _item);
	void drawFilters(SnapshotFilter& _tmp_filter, FilterItem& _tmp_item);
	int contextMenuColumn();
	bool actionButton(const char* _label);
	void appendCsvCell(std::string& _row, const std::string& _value);
}
