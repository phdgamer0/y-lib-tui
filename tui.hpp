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

extern ymmlib::Class *elementClass, *colorClass, *gradientClass, *boxClass, *canvasClass, *surfaceClass, *componentClass, *eventClass;
extern std::unique_ptr<ymmlib::Caller> callFn;

Value wrapElement(ftxui::Element e);
// an Element object, or a str (shown as text)
ftxui::Element elementOf(const Value &v, const std::string &fn, int l, int c);
ftxui::Elements elementsOf(const Value &list, const std::string &fn, int l, int c);
// a Color object, a palette name ("Red", "DarkOliveGreen1"), "#rrggbb", "#rgb" or "default"
ftxui::Color colorOf(const Value &v, const std::string &fn, int l, int c);
Value wrapColor(ftxui::Color c);
ftxui::BorderStyle borderStyleOf(const std::string &name, const std::string &fn, int l, int c);
ftxui::Direction directionOf(const std::string &name, const std::string &fn, int l, int c);
// a y-- function Element -> Element, or the name of a style ("bold", "center", ...)
ftxui::Decorator decoratorOf(const Value &v, const std::string &fn, int l, int c);
// a dict of cell attributes -> a function that sets them: {"color", "bgcolor", "bold", "dim", "italic", "inverted", "underlined", "underlinedDouble", "blink", "strikethrough", "char"}
std::function<void(ftxui::Cell &)> stylizerOf(const Value &dict, const std::string &fn, int l, int c);
// Calls a y-- function from inside FTXUI. An error is kept (the first one) and raised by raisePending() when the
// library call that led here returns: an exception must not cross FTXUI's own frames while the terminal is in raw mode.
Value safeCall(const Value &fn, const std::vector<Value> &args);
void raisePending();
Value wrapEvent(ftxui::Event e);
// an Event object, or a key name ("Return", "a")
ftxui::Event eventOf(const Value &v, const std::string &fn, int l, int c);

inline bool isInstanceOf(const Value &v, const char *cls) {
	if (v.type != ValueType::INSTANCE)
		return false;
	for (auto *k : static_cast<InstanceObject *>(v.ref.get())->klass->mro)
		if (k->name == cls)
			return true;
	return false;
}
inline Value dictOf(const std::vector<std::pair<std::string, Value>> &kv) {
	std::unordered_map<Value, Value, ValueHash, ValueEqual> items;
	for (const auto &p : kv)
		items[Value::String(p.first)] = p.second;
	return Value::Dict(items);
}
inline std::string lowerCase(std::string s) {
	for (char &ch : s)
		ch = (char)tolower((unsigned char)ch);
	return s;
}

void registerDom(ymmlib::Module &m);
void registerScreen(ymmlib::Module &m);
void registerTable(ymmlib::Module &m);
void registerComponents(ymmlib::Module &m);
void registerApp(ymmlib::Module &m);
