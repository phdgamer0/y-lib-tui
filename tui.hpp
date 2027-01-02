// shared by the files of the Tui library
#pragma once
#include "ymmlib.hpp"
#include <ftxui/component/component.hpp>
#include <ftxui/dom/canvas.hpp>
#include <ftxui/dom/elements.hpp>
#include <ftxui/dom/table.hpp>
#include <ftxui/screen/color.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/screen/screen.hpp>
#include <ftxui/screen/string.hpp>

extern ymmlib::Class *elementClass, *colorClass, *gradientClass, *boxClass, *canvasClass, *screenClass, *componentClass, *eventClass, *cellClass, *flexConfigClass, *entryStateClass, *inputStateClass, *windowStateClass, *terminalInfoClass;
extern std::unique_ptr<ymmlib::Caller> callFn;

// the types written in kit signatures
#define T_ELEMENT "Element | Component | str"
#define T_COLOR "Color | Palette | vector[num] | list[num]"
#define T_SHOWN "Element | str" // what a function that draws gives back (anything else is left out: the code looks)
#define T_STYLE "Style | function[(Element) -> " T_SHOWN "]"
#define T_CELLSTYLE T_COLOR " | Cell | dict[str, " T_COLOR " | str | bool]"
#define T_ACTION "function[() -> None]"

Value wrapElement(ftxui::Element e);
// the element, which keeps the component alive: FTXUI's component elements point into the component
ftxui::Element keepAlive(ftxui::Element e, ftxui::Component owner);
// an Element object, a Component (shown as what it renders now), or a str (shown as text)
ftxui::Element elementOf(const Value &v, const std::string &fn, int l, int c);
ftxui::Elements elementsOf(const Value &list, const std::string &fn, int l, int c);
// a Color object, a Palette member or palette index (0 to 255), or a vector/list <r, g, b> or <r, g, b, a>
ftxui::Color colorOf(const Value &v, const std::string &fn, int l, int c);
Value wrapColor(ftxui::Color c);
ftxui::BorderStyle borderStyleOf(long long v);
ftxui::Direction directionOf(long long v);
// a Style member or a y-- function Element -> Element
ftxui::Decorator decoratorOf(const Value &v, const std::string &fn, int l, int c);
// what to change in a cell: a Color (text color), a Cell (all of it) or a dict of attributes with the keys
// "color", "bgcolor", "character", and the bools "bold", "dim", "italic", "inverted", "underlined",
// "underlined_double", "blink", "strikethrough", "automerge"
std::function<void(ftxui::Cell &)> stylizerOf(const Value &v, const std::string &fn, int l, int c);
// a Cell object -> FTXUI's cell (the hyperlink is not carried: it is an index into a screen)
ftxui::Cell cellOf(const Value &v, const std::string &fn, int l, int c);
// Calls a y-- function from inside FTXUI. An error is kept (the first one) and raised by raisePending() when the
// library call that led here returns: an exception must not cross FTXUI's own frames while the terminal is in raw mode.
Value safeCall(const Value &fn, const std::vector<Value> &args);
void raisePending();
// lay an element out on a grid (0: as big as it asks for, at most the terminal)
ftxui::Screen drawElement(ftxui::Element e, long long w, long long h, const std::string &fn, int l, int c);
std::string plainText(const ftxui::Screen &s);
Value wrapScreen(ftxui::Screen s);
ftxui::Screen &screenHandle(const Value &v, int l, int c);
Value wrapEvent(ftxui::Event e);
ftxui::Event eventOf(const Value &v, const std::string &fn, int l, int c);
// an object with fields and no resource (EntryState, InputState, ...)
Value fieldsObject(ymmlib::Class *cls, const std::vector<std::pair<std::string, Value>> &kv);
Value fieldOf(const Value &v, const char *name);
Value vec2(double x, double y);

inline bool isInstanceOf(const Value &v, const char *cls) {
	if (v.type != ValueType::INSTANCE)
		return false;
	for (auto *k : static_cast<InstanceObject *>(v.ref.get())->klass->mro)
		if (k->name == cls)
			return true;
	return false;
}
inline Value dictOf(const std::vector<std::pair<std::string, Value>> &kv) {
	ValueMap items;
	for (const auto &p : kv)
		items[Value::String(p.first)] = p.second;
	return Value::Dict(items);
}
inline bool isFunction(const Value &v) { return v.type == ValueType::FUNCTION || v.type == ValueType::NATIVE_FUNCTION || v.type == ValueType::OVERLOAD; }

void registerEnums(ymmlib::Module &m);
void registerDom(ymmlib::Module &m);
void registerScreen(ymmlib::Module &m);
void registerTable(ymmlib::Module &m);
void registerComponents(ymmlib::Module &m);
void registerApp(ymmlib::Module &m);
