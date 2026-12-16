#include "../Common/pch.h"
#include "GuiInternal.h"
#include "GuiWidgets.h"
#include "imgui_internal.h"
#include "../../lib/imgui/misc/cpp/imgui_stdlib.h"

namespace ImGui
{
	void HelpMarker(const char* _text)
	{
		ImGui::TextDisabled("(?)");
		if (ImGui::IsItemHovered())
		{
			ImGui::BeginTooltip();
			ImGui::PushTextWrapPos(ImGui::GetFontSize() * 35.0f);
			ImGui::TextUnformatted(_text);
			ImGui::PopTextWrapPos();
			ImGui::EndTooltip();
		}
	}

	void HelpMarker(const char* _fmt, ...)
	{
		ImGui::TextDisabled("(?)");
		if (ImGui::IsItemHovered())
		{
			ImGui::BeginTooltip();
			ImGui::PushTextWrapPos(ImGui::GetFontSize() * 35.0f);
			va_list args;
			va_start(args, _fmt);
			ImGui::TextV(_fmt, args);
			va_end(args);
			ImGui::PopTextWrapPos();
			ImGui::EndTooltip();
		}
	}

	void AddColumnProportionBar(float _proportion, const char* _text_begin, const char* _text_end)
	{
		if (_text_begin == nullptr) {
			return;
		}

		auto draw_list = GetWindowDrawList();
		if (draw_list == nullptr) {
			return;
		}

		auto p0 = GetCursorScreenPos();

		auto p1 = p0;

		auto column_width = GetColumnWidth(-1);

		// draw proportion bar...
		p1.x += std::ceil(column_width * _proportion);

		p1.y += GetTextLineHeight();

		draw_list->AddRectFilled(p0, p1, GetColorU32(ImGuiCol_PlotHistogram));

		// draw text after the bar...
		p1.x += GetStyle().ItemSpacing.x;

		p1.y -= GetTextLineHeight();

		// if the text goes past the end of the column, move it back into the column (over the proportion bar)...
		auto text_sz = CalcTextSize(_text_begin, _text_end);

		if ((p1.x + text_sz.x) > (p0.x + column_width))
		{
			p1.x -= (p1.x + text_sz.x) - (p0.x + column_width);

			// dont move the text too far left.
			if (p1.x < (p0.x + GetStyle().ItemSpacing.x)) {
				p1.x = p0.x + GetStyle().ItemSpacing.x;
			}
		}

		draw_list->AddText(p1, GetColorU32(ImGuiCol_Text), _text_begin, _text_end);
	}

	void BeginWindowPopupAndHover(std::function<void(void)> _popup_callback, std::function<void(void)> _hover_callback)
	{
		auto window = ImGui::GetCurrentWindow();
		if (window == nullptr) {
			return;
		}

		ImRect rect = window->TitleBarRect();

		if (window->DockIsActive) {
			rect = window->DC.DockTabItemRect;
		}

		bool hovered = false;

		if (ImGui::IsMouseHoveringRect(rect.Min, rect.Max, false))
		{
			hovered = true;

			if (ImGui::IsMouseReleased(ImGuiMouseButton_Right))
			{
				if (_popup_callback != nullptr) {
					ImGui::OpenPopup("##PopupAndHover");
				}
			}
		}

		if (ImGui::BeginPopup("##PopupAndHover", ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings))
		{
			if (_popup_callback != nullptr) {
				_popup_callback();
			}

			ImGui::EndPopup();
		}
		else if (hovered)
		{
			if (_hover_callback != nullptr) {
				_hover_callback();
			}
		}
	}

	void BeginItemPopupAndHover(std::function<void(void)> _popup_callback, std::function<void(void)> _hover_callback)
	{
		bool hovered = false;

		if (ImGui::IsItemHovered())
		{
			hovered = true;

			if (ImGui::IsMouseReleased(ImGuiMouseButton_Right))
			{
				if (_popup_callback != nullptr) {
					ImGui::OpenPopup("##ItemPopupAndHover");
				}
			}
		}

		if (ImGui::BeginPopup("##ItemPopupAndHover", ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings))
		{
			if (_popup_callback != nullptr) {
				_popup_callback();
			}

			ImGui::EndPopup();
		}
		else if (hovered)
		{
			if (_hover_callback != nullptr) {
				_hover_callback();
			}
		}
	}
}

// A single selectable owns the whole row. The table supplies the column under
// the pointer, including clicks on blank space inside a cell.
int Gui::contextMenuColumn()
{
	if (ImGui::IsMouseReleased(ImGuiMouseButton_Right) && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenBlockedByPopup))
	{
		const int column = ImGui::TableGetHoveredColumn();
		if (column >= 0 && column < ImGui::TableGetColumnCount()) {
			return column;
		}
	}
	return -1;
}

void Gui::addFilter(SnapshotFilter& _filter, const FilterItem& _item)
{
	// Double-clicking an existing rule copies its editable fields. A new
	// rule starts enabled and must parse its own value after edits.
	_filter.items.emplace_back(_item.id, _item.match, _item.value, _item.action, true);
	++_filter.enabled_count;
}

void Gui::drawFilters(SnapshotFilter& _tmp_filter, FilterItem& _tmp_item)
{
	if (ImGui::BeginCombo("ID", SnapshotFilter::AllocationColumnIDNames[_tmp_item.id]))
	{
		for (int id = 0; id < ARRAYSIZE(SnapshotFilter::AllocationColumnIDNames); id++)
		{
			if (id == AllocationColumnID::AllocationColumnID_Count) {
				continue; // dont allow filter by count
			}

			ImGui::PushID(id);

			if (ImGui::Selectable(SnapshotFilter::AllocationColumnIDNames[id], id == _tmp_item.id)) {
				_tmp_item.id = (AllocationColumnID)id;
			}

			ImGui::PopID();
		}

		ImGui::EndCombo();
	}

	ImGui::Combo("Match", (int*)&_tmp_item.match, SnapshotFilter::FilterMatchNames, ARRAYSIZE(SnapshotFilter::FilterMatchNames));

	ImGui::InputText("Value", &_tmp_item.value);

	ImGui::Combo("Action", (int*)&_tmp_item.action, SnapshotFilter::FilterActionNames, ARRAYSIZE(SnapshotFilter::FilterActionNames));

	ImGui::BeginDisabled(_tmp_item.value.empty());
	if (ImGui::Button("Add")) {
		addFilter(_tmp_filter, _tmp_item);
	}
	ImGui::EndDisabled();

	ImGui::Separator();

	ImGui::BeginChild("##FilterItems", ImVec2(-FLT_MIN, (ImGui::GetTextLineHeight() * 10)), false, ImGuiWindowFlags_HorizontalScrollbar);

	for (auto it = _tmp_filter.items.begin(), max_it = _tmp_filter.items.end(); it != max_it; ++it)
	{
		ImGui::PushID(static_cast<int>(it - _tmp_filter.items.begin()));

		if (ImGui::Checkbox("", &it->enabled))
		{
			if (it->enabled) {
				_tmp_filter.enabled_count++;
			}
			else {
				_tmp_filter.enabled_count--;
			}
		}

		ImGui::SameLine();

		ImGui::Text(
			"If %s %s \"%s\" then %s",
			SnapshotFilter::AllocationColumnIDNames[it->id],
			SnapshotFilter::FilterMatchNames[it->match],
			it->value.c_str(),
			SnapshotFilter::FilterActionNames[it->action]
		);

		if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) {
			_tmp_item = *it;
		}

		ImGui::SameLine();

		ImGui::BeginDisabled(it == _tmp_filter.items.begin());
		const bool move_up = ImGui::Button("Up");
		ImGui::EndDisabled();
		if (move_up)
		{
			std::iter_swap(it, it - 1);
			ImGui::PopID();
			break;
		}

		ImGui::SameLine();

		ImGui::BeginDisabled(it == max_it - 1);
		const bool move_down = ImGui::Button("Down");
		ImGui::EndDisabled();
		if (move_down)
		{
			std::iter_swap(it, it + 1);
			ImGui::PopID();
			break;
		}

		ImGui::SameLine();

		if (ImGui::Button("Delete"))
		{
			if (it->enabled) {
				_tmp_filter.enabled_count--;
			}

			_tmp_filter.items.erase(it);

			ImGui::PopID();
			break;
		}

		ImGui::PopID();
	}

	ImGui::EndChild();
}

bool Gui::actionButton(const char* _label)
{
	ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(0, 127, 70, 128));
	ImGui::PushStyleColor(ImGuiCol_ButtonHovered, IM_COL32(0, 127, 70, 200));
	ImGui::PushStyleColor(ImGuiCol_ButtonActive, IM_COL32(0, 127, 70, 255));
	const bool pressed = ImGui::Button(_label);
	ImGui::PopStyleColor(3);
	return pressed;
}

void Gui::appendCsvCell(std::string& _row, const std::string& _value)
{
	if (!_row.empty()) {
		_row += ',';
	}

	// Quote an empty first field so the next field still gets a delimiter.
	if (!_value.empty() && _value.find_first_of(",\"\r\n") == std::string::npos) {
		_row += _value;
		return;
	}

	_row += '"';
	for (char ch : _value)
	{
		if (ch == '"') {
			_row += '"';
		}
		_row += ch;
	}
	_row += '"';
}
