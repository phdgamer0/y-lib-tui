// Interactive components: buttons, inputs, menus, containers, custom components, and the events that drive them.
// FTXUI binds a component to variables of the program by pointer. Here each component owns that state (in a
// State kept alive by the component itself), and y-- reads and writes it through the methods of its class.
#include "tui.hpp"
#include "enums.hpp"
#include <ftxui/component/animation.hpp>
#include <ftxui/component/component_options.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/component/mouse.hpp>
using namespace ymmlib;
using namespace ftxui;

Class *componentClass = nullptr, *eventClass = nullptr, *entryStateClass = nullptr, *inputStateClass = nullptr, *windowStateClass = nullptr;

struct State {
	Class *cls = nullptr;
	std::string label, text, placeholder;
	std::vector<std::string> entries;
	int selected = 0, focused = 0, cursor = 0, size = 20, left = 0, top = 0, width = 20, height = 10, ival = 0;
	float fval = 0;
	double lo = 0, hi = 0;
	bool flag = false, hover = false, password = false, multiline = true, insert = true, isInt = true, byFunction = false;
};
// a component that keeps the State (and so the memory FTXUI points into) alive, and shows its one child
class Holder : public ComponentBase {
  public:
	std::shared_ptr<State> st = std::make_shared<State>();
};
using HolderP = std::shared_ptr<Holder>;

// the object of a component: of the class that made it, or a plain Component
static Value wrapComponent(Component c) {
	Class *cls = componentClass;
	if (auto *h = dynamic_cast<Holder *>(c.get()))
		cls = h->st->cls;
	return cls->make(new Component(std::move(c)));
}
static Component componentOf(const Value &v, const std::string &fn, int l, int c) {
	if (!isInstanceOf(v, "Component"))
		throw TypeError(fn + ": expected a Component, got " + typeOf(v), l, c);
	return *static_cast<Component *>(componentClass->handleOf(v, l, c));
}
static Components componentsOf(const Value &list, const std::string &fn, int l, int c) {
	Components out;
	for (const auto &e : static_cast<ListObject *>(list.ref.get())->elements)
		out.push_back(componentOf(e, fn, l, c));
	return out;
}
static std::vector<std::string> stringsOf(const Value &list) {
	std::vector<std::string> out;
	for (const auto &e : static_cast<ListObject *>(list.ref.get())->elements)
		out.push_back(e.asString());
	return out;
}
static State *stateOf(Args &a) {
	Component c = *a.handle<Component>();
	auto *h = dynamic_cast<Holder *>(c.get());
	if (!h)
		throw TypeError("Tui.Component: this component keeps no value", a.line, a.col);
	return h->st.get();
}
// the container behind a container class (the Holder wraps it); any other component is its own target
static Component targetOf(const Component &c) {
	auto *h = dynamic_cast<Holder *>(c.get());
	return h && h->ChildCount() > 0 ? h->ChildAt(0) : c;
}
// an options dict, read key by key; a key nobody asked for is an error
struct Opts {
	std::unordered_map<std::string, Value> kv;
	std::string fn;
	int l, c;
	Opts(Args &a, size_t i, const std::string &f) : fn(f), l(a.line), c(a.col) {
		if (a.has(i))
			for (const auto &e : static_cast<DictObject *>(a.v(i).ref.get())->items)
				kv[e.first.type == ValueType::STRING ? e.first.asString() : ""] = e.second;
	}
	bool take(const char *k, Value &out) {
		auto it = kv.find(k);
		if (it == kv.end())
			return false;
		out = it->second;
		kv.erase(it);
		return true;
	}
	bool fnc(const char *k, Value &out) {
		if (!take(k, out))
			return false;
		if (!isFunction(out))
			throw TypeError(fn + ": option \"" + k + "\" must be a function", l, c);
		return true;
	}
	bool flag(const char *k, bool &out) {
		Value v;
		if (!take(k, v))
			return false;
		if (v.type != ValueType::BOOL)
			throw TypeError(fn + ": option \"" + std::string(k) + "\" must be a bool", l, c);
		out = v.asBool();
		return true;
	}
	bool num(const char *k, double &out) {
		Value v;
		if (!take(k, v))
			return false;
		if (v.type != ValueType::INT && v.type != ValueType::FLOAT)
			throw TypeError(fn + ": option \"" + std::string(k) + "\" must be a number", l, c);
		out = v.type == ValueType::INT ? (double)v.asInt() : v.asFloat();
		if (!(out >= -1e9 && out <= 1e9))
			throw ValueError(fn + ": option \"" + std::string(k) + "\" is out of range (limit: one billion)", l, c);
		return true;
	}
	bool col(const char *k, Color &out) {
		Value v;
		if (!take(k, v))
			return false;
		out = colorOf(v, fn + " option \"" + k + "\"", l, c);
		return true;
	}
	// a member of the enum called `type`
	bool en(const char *k, const char *type, long long &out) {
		Value v;
		if (!take(k, v))
			return false;
		auto e = enumTypes().find(type);
		if (v.type != ValueType::INT || e == enumTypes().end() || !enumHas(e->second, v))
			throw TypeError(fn + ": option \"" + std::string(k) + "\" must be a " + type + " member, got " + typeOf(v), l, c);
		out = v.asInt();
		return true;
	}
	void done(const char *allowed) {
		if (!kv.empty())
			throw ValueError(fn + ": unknown option \"" + kv.begin()->first + "\" (use " + allowed + ")", l, c);
	}
};
static std::function<void()> callback(const Value &f) {
	return [f] { safeCall(f, {}); };
}
// the look of one entry, drawn by a y-- function: it gets an EntryState (label, state, active, focused, index)
static std::function<Element(const EntryState &)> entryTransform(const Value &f) {
	return [f](const EntryState &s) -> Element {
		Value r = safeCall(f, {fieldsObject(entryStateClass, {{"label", Value::String(s.label)}, {"state", Value::Bool(s.state)}, {"active", Value::Bool(s.active)}, {"focused", Value::Bool(s.focused)}, {"index", Value::Int(s.index)}})});
		if (isInstanceOf(r, "Element") || r.type == ValueType::STRING)
			return elementOf(r, "transform", 0, 0);
		return text(s.label);
	};
}
// an element made by a y-- function with no argument (menu prefix, infix, postfix)
static std::function<Element()> elementMaker(const Value &f) {
	return [f]() -> Element {
		Value r = safeCall(f, {});
		return isInstanceOf(r, "Element") || r.type == ValueType::STRING ? elementOf(r, "element function", 0, 0) : emptyElement();
	};
}
// "foreground_colors" / "background_colors": [inactive, active], animated between the two
static void entryColors(Opts &o, AnimatedColorsOption &out, Args &a) {
	for (int bg = 0; bg < 2; bg++) {
		Value v;
		const char *k = bg ? "background_colors" : "foreground_colors";
		if (!o.take(k, v))
			continue;
		if (v.type != ValueType::LIST || static_cast<ListObject *>(v.ref.get())->elements.size() != 2)
			throw TypeError(o.fn + ": option \"" + k + "\" must be a list [inactive color, active color]", a.line, a.col);
		auto &e = static_cast<ListObject *>(v.ref.get())->elements;
		(bg ? out.background : out.foreground).Set(colorOf(e[0], o.fn, a.line, a.col), colorOf(e[1], o.fn, a.line, a.col));
	}
}
static HolderP holder(Class *cls) {
	auto h = std::make_shared<Holder>();
	h->st->cls = cls;
	return h;
}
static void *finish(const HolderP &h, Component inner) {
	h->Add(std::move(inner));
	return new Component(h);
}
// ints that FTXUI keeps in an int
static void small(Args &a, size_t from, size_t to, const char *fn) {
	for (size_t i = from; i < to; i++)
		if (a.i(i) < -1000000000 || a.i(i) > 1000000000)
			throw ValueError(std::string(fn) + ": " + std::to_string(a.i(i)) + " is too big (limit: one billion)", a.line, a.col);
}
static void checkIndex(Args &a, long long v, size_t n, const char *fn, const char *what) {
	if (v < 0 || (size_t)v >= n)
		throw IndexError(std::string(fn) + ": " + what + " " + std::to_string(v) + " out of range (" + std::to_string(n) + ")", a.line, a.col);
}

// ------------------------------------------------------------------------------------------------ events
// the y-- object of an event, with its facts as fields
static void fillEvent(InstanceObject *o, Event e) {
	auto &f = o->fields;
	long long key = keyOf(e);
	f["kind"] = Value::Int(e.is_mouse() ? 2 : e.is_character() ? 1 : key ? 0 : 3);
	f["key"] = Value::Int(e.is_character() || e.is_mouse() ? 0 : key);
	f["character"] = Value::String(e.is_character() ? e.character() : "");
	f["raw"] = Value::String(e.input()); // the bytes the terminal sent
	f["x"] = Value::Int(e.is_mouse() ? e.mouse().x : e.is_cursor_position() ? e.cursor_x() : 0);
	f["y"] = Value::Int(e.is_mouse() ? e.mouse().y : e.is_cursor_position() ? e.cursor_y() : 0);
	f["button"] = Value::Int(e.is_mouse() ? (long long)e.mouse().button : 3);
	f["motion"] = Value::Int(e.is_mouse() ? (long long)e.mouse().motion : 1);
	f["shift"] = Value::Bool(e.is_mouse() && e.mouse().shift);
	f["meta"] = Value::Bool(e.is_mouse() && e.mouse().meta);
	f["control"] = Value::Bool(e.is_mouse() && e.mouse().control);
}
Value wrapEvent(Event e) {
	Value v = eventClass->make(new Event(e));
	fillEvent(static_cast<InstanceObject *>(v.ref.get()), e);
	return v;
}
static Event characterEvent(const std::string &s, const std::string &fn, int l, int c) {
	if (s.empty() || Utf8ToGlyphs(s).size() > 2 || string_width(s) > 2 || s.find_first_of("\x1b") != std::string::npos || !(s.size() == 1 || (unsigned char)s[0] >= 0x80))
		throw ValueError(fn + ": '" + s + "' is not one character; use Key.<name> for a special key", l, c);
	return Event::Character(s);
}
Event eventOf(const Value &v, const std::string &fn, int l, int c) {
	if (v.type == ValueType::STRING)
		return characterEvent(v.asString(), fn, l, c);
	if (v.type == ValueType::INT) {
		if (v.asInt() == 0)
			throw ValueError(fn + ": Key.NONE stands for no key; give a real Key member", l, c);
		if (v.asInt() < 1 || (size_t)v.asInt() > keys().size())
			throw ValueError(fn + ": " + std::to_string(v.asInt()) + " is not a Key member", l, c);
		return keys()[(size_t)v.asInt() - 1].event;
	}
	if (!isInstanceOf(v, "Event"))
		throw TypeError(fn + ": expected an Event, a Key member or a character, got " + typeOf(v), l, c);
	return *static_cast<Event *>(eventClass->handleOf(v, l, c));
}

// ------------------------------------------------------------------------------------------------ custom
class Custom : public ComponentBase {
  public:
	Value render, event, anim;
	bool hasRender = false, hasEvent = false, hasAnim = false, focusable = true;
	Element OnRender() override {
		if (!hasRender)
			return ComponentBase::OnRender();
		Value r = safeCall(render, {Value::Bool(Focused())});
		return isInstanceOf(r, "Element") || r.type == ValueType::STRING ? elementOf(r, "render", 0, 0) : text("");
	}
	bool OnEvent(Event e) override {
		if (hasEvent) {
			Value r = safeCall(event, {wrapEvent(e)});
			if (r.type == ValueType::BOOL && r.asBool())
				return true;
		}
		return ComponentBase::OnEvent(e);
	}
	void OnAnimation(animation::Params &p) override {
		if (hasAnim)
			safeCall(anim, {Value::Float(p.duration().count())});
		ComponentBase::OnAnimation(p);
	}
	bool Focusable() const override { return focusable || ComponentBase::Focusable(); }
};

struct Anim { // an Animator with the float it drives
	std::unique_ptr<float> value;
	std::unique_ptr<animation::Animator> animator;
};

void registerComponents(Module &m) {
	Class &Ev = m.cls("Event", "A key press or a mouse action. Fields (read them, changing them does nothing): kind (EventKind), key (a Key member, NONE for a typed character or a mouse event), character (the typed character, else \"\"), raw (the bytes the terminal sent), and for a mouse event x, y, button (MouseButton), motion (MouseMotion), shift, meta, control.");
	eventClass = &Ev;
	for (const char *p : {"kind", "key", "x", "y", "button", "motion"}) Ev.property(p, "int", "");
	for (const char *p : {"character", "raw"}) Ev.property(p, "str", "");
	for (const char *p : {"shift", "meta", "control"}) Ev.property(p, "bool", "");
	Ev.resource([](void *p) { delete static_cast<Event *>(p); });
	Ev.ctor({{"key", "Key | str"}}, "The event of a key: a Key member (Key.RETURN, Key.ARROW_UP, Key.CTRL_C, ...), or a str of one character (\"a\", \"é\").", [](Args &a) -> void * {
		Event e = eventOf(a.v(0), "Tui.Event", a.line, a.col);
		fillEvent(a.self(), e);
		return new Event(e);
	});
	Ev.staticFn("mouse", {{"x", "int"}, {"y", "int"}, {"button?", "MouseButton"}, {"motion?", "MouseMotion"}, {"*modifiers", "Modifier"}}, "Event", "A mouse event at a cell: button default LEFT, motion default PRESSED, then any of Modifier.SHIFT, META, CONTROL.", [](Args &a) {
		small(a, 0, 2, "Tui.Event.mouse");
		Mouse mo;
		mo.x = (int)a.i(0);
		mo.y = (int)a.i(1);
		mo.button = (Mouse::Button)(a.has(2) ? a.i(2) : 0);
		mo.motion = (Mouse::Motion)(a.has(3) ? a.i(3) : 1);
		long long mods = a.flags(4, "modifiers");
		mo.shift = mods & 1;
		mo.meta = mods & 2;
		mo.control = mods & 4;
		return wrapEvent(Event::Mouse("", mo));
	});
	Ev.staticFn("special", {{"raw", "str"}}, "Event", "An event from the bytes a terminal sends for a key, such as \"\\x1b[A\".", [](Args &a) {
		if (a.s(0).empty())
			throw ValueError("Tui.Event.special: raw must not be empty", a.line, a.col);
		return wrapEvent(Event::Special(a.s(0)));
	});
	Ev.method("is_key", {{"key", "Key | str | Event"}}, "bool", "True when this is the event of that key.", [](Args &a) { return Value::Bool(*a.handle<Event>() == eventOf(a.v(0), "Tui.Event.is_key", a.line, a.col)); });
	Ev.method("describe", {}, "str", "A text that says what the event is, for logs.", [](Args &a) { return Value::String(a.handle<Event>()->DebugString()); });
	Ev.method("__equals__", {{"other", "any"}}, "bool", "Same key, character or mouse action (Events, Key members and characters compare).", [](Args &a) {
		try {
			return Value::Bool(*a.handle<Event>() == eventOf(a.v(0), "Tui.Event", a.line, a.col));
		} catch (const LangError &) {
			return Value::Bool(false);
		}
	});
	Ev.method("__to_string__", {}, "str", "Event(...)", [](Args &a) { return Value::String("Event(" + a.handle<Event>()->DebugString() + ")"); });

	entryStateClass = &m.cls("EntryState", "What a transform function of a Button, Checkbox, Menu or Radiobox gets to draw one entry. Fields: label (str), state (bool: ticked, selected), active (bool), focused (bool), index (int, -1 when there is none).");
	inputStateClass = &m.cls("InputState", "What the transform function of an Input gets to draw it. Fields: element (the Element FTXUI drew), hovered, focused, is_placeholder (bools).");
	windowStateClass = &m.cls("WindowState", "What the render function of a FloatingWindow gets to draw it. Fields: inner (Element), title (str), active, drag, resize, hover_left, hover_right, hover_top, hover_down (bools).");
	entryStateClass->property("label", "str", "").property("index", "int", "");
	for (const char *p : {"state", "active", "focused"}) entryStateClass->property(p, "bool", "");
	inputStateClass->property("element", "Element", "");
	for (const char *p : {"hovered", "focused", "is_placeholder"}) inputStateClass->property(p, "bool", "");
	windowStateClass->property("inner", "Element", "").property("title", "str", "");
	for (const char *p : {"active", "drag", "resize", "hover_left", "hover_right", "hover_top", "hover_down"}) windowStateClass->property(p, "bool", "");

	Class &C = m.cls("Component", "Something the user can act on: it draws itself and reacts to events. It is the base of Button, Input, Menu, Vertical and the other classes that make one. A component made here owns its value; read and change it with the methods of its class (text for an Input, checked for a Checkbox, selected for a Menu, value for a Slider, ...).");
	componentClass = &C;
	C.resource([](void *p) { delete static_cast<Component *>(p); });
	C.ctor({}, "Component is a base class: make a Button, Input, Vertical, Renderer... instead.", [](Args &a) -> void * {
		throw TypeError("Tui.Component is a base class: make a Button, Input, Vertical, Renderer, ... instead", a.line, a.col);
	});
	auto self = [](Args &a) { return *a.handle<Component>(); };
	auto sub = [&](const char *name, const char *doc) -> Class & {
		Class &c = m.cls(name, doc);
		c.inherits(C);
		return c;
	};

	// ---- containers
	auto container = [&](const char *name, const char *doc, int kind) {
		Class &K = sub(name, doc);
		Class *kp = &K;
		std::string fn = std::string("Tui.") + name;
		std::vector<Param> ps{{"children", "list[Component]"}};
		if (kind != 3)
			ps.push_back({"selected?", "int"});
		K.ctor(ps, doc, [fn, kind, kp](Args &a) -> void * {
			HolderP h = holder(kp);
			Components cs = componentsOf(a.v(0), fn, a.line, a.col);
			if (kind != 3 && a.has(1)) {
				if (a.i(1) < 0 || (!cs.empty() && (size_t)a.i(1) >= cs.size()) || (cs.empty() && a.i(1) != 0))
					throw IndexError(fn + ": selected " + std::to_string(a.i(1)) + " out of range (" + std::to_string(cs.size()) + " children)", a.line, a.col);
				h->st->selected = (int)a.i(1);
			}
			return finish(h, kind == 0 ? Container::Vertical(cs, &h->st->selected) : kind == 1 ? Container::Horizontal(cs, &h->st->selected) : kind == 2 ? Container::Tab(cs, &h->st->selected) : Container::Stacked(cs));
		});
		return kp;
	};
	Class *Vertical = container("Vertical", "The children one under the other; the arrow keys Up and Down (and Tab) move between them. selected is the child that has the focus.", 0);
	Class *Horizontal = container("Horizontal", "The children side by side; the arrow keys Left and Right (and Tab) move between them.", 1);
	Class *Tab = container("Tab", "Only the selected child is shown and gets the events: the pages of a tab view. Change the page with set_selected.", 2);
	container("Stacked", "The children on top of each other, the first one in front and first to get the events: for floating windows.", 3);

	// ---- widgets
	Class &Bt = sub("Button", "A button; on_click() runs on Return or a mouse click.");
	Class *btp = &Bt;
	Bt.ctor({{"label", "str"}, {"on_click", T_ACTION}, {"options?", "dict"}, {"%style", "ButtonStyle"}, {"%background", T_COLOR}, {"%foreground", T_COLOR}, {"%background_active", T_COLOR}, {"%foreground_active", T_COLOR}, {"%foreground_colors", "list[" T_COLOR "]"}, {"%background_colors", "list[" T_COLOR "]"}, {"%transform", "function[(EntryState) -> " T_SHOWN "]"}}, "A button. options: \"style\" (ButtonStyle: SIMPLE default, ASCII, BORDER, ANIMATED), for the animated style the colors \"background\", \"foreground\", \"background_active\", \"foreground_active\"; \"foreground_colors\" and \"background_colors\" ([inactive, active] colors, faded between); \"transform\" (a function that draws the button from an EntryState).", [btp](Args &a) -> void * {
		Opts o(a, 2, "Tui.Button");
		HolderP h = holder(btp);
		h->st->label = a.s(0);
		long long style = 0;
		o.en("style", "ButtonStyle", style);
		Color bg, fg, bga, fga;
		bool hasBg = o.col("background", bg), hasFg = o.col("foreground", fg), hasBga = o.col("background_active", bga), hasFga = o.col("foreground_active", fga);
		ButtonOption opt = style == 0 ? ButtonOption::Simple() : style == 1 ? ButtonOption::Ascii() : style == 2 ? ButtonOption::Border() : ButtonOption::Animated();
		if (style == 3 && hasBg)
			opt = hasFg && hasBga && hasFga ? ButtonOption::Animated(bg, fg, bga, fga) : hasFg ? ButtonOption::Animated(bg, fg) : ButtonOption::Animated(bg);
		Value tf;
		if (o.fnc("transform", tf))
			opt.transform = entryTransform(tf);
		entryColors(o, opt.animated_colors, a);
		o.done("style, background, foreground, background_active, foreground_active, foreground_colors, background_colors, transform");
		opt.label = &h->st->label;
		opt.on_click = callback(a.v(1));
		return finish(h, Button(opt));
	});
	Class &Cb = sub("Checkbox", "A box the user ticks with Space, Return or the mouse.");
	Class *cbp = &Cb;
	Cb.ctor({{"label", "str"}, {"checked?", "bool"}, {"options?", "dict"}, {"%on_change", T_ACTION}, {"%transform", "function[(EntryState) -> " T_SHOWN "]"}}, "A checkbox. options: \"on_change\" (a function called after a change), \"transform\" (a function that draws it from an EntryState).", [cbp](Args &a) -> void * {
		Opts o(a, 2, "Tui.Checkbox");
		HolderP h = holder(cbp);
		h->st->label = a.s(0);
		h->st->flag = a.has(1) && a.b(1);
		CheckboxOption opt = CheckboxOption::Simple();
		Value f;
		if (o.fnc("on_change", f))
			opt.on_change = callback(f);
		if (o.fnc("transform", f))
			opt.transform = entryTransform(f);
		o.done("on_change, transform");
		opt.label = &h->st->label;
		opt.checked = &h->st->flag;
		return finish(h, Checkbox(opt));
	});
	Class &In = sub("Input", "A field the user types into.");
	Class *inp = &In;
	In.ctor({{"text?", "str"}, {"placeholder?", "str"}, {"options?", "dict"}, {"%password", "bool"}, {"%multiline", "bool"}, {"%insert", "bool"}, {"%on_change", T_ACTION}, {"%on_enter", T_ACTION}, {"%style", "InputStyle"}, {"%transform", "function[(InputState) -> " T_SHOWN "]"}}, "A field. options: \"password\" (show stars), \"multiline\" (default true; false makes Return call on_enter only), \"insert\" (default true; false overtypes), \"on_change\", \"on_enter\" (functions), \"style\" (InputStyle: PLAIN default, SPACIOUS), \"transform\" (a function that draws the field from an InputState).", [inp](Args &a) -> void * {
		Opts o(a, 2, "Tui.Input");
		HolderP h = holder(inp);
		State *st = h->st.get();
		st->text = a.has(0) ? a.s(0) : "";
		st->placeholder = a.has(1) ? a.s(1) : "";
		st->cursor = (int)st->text.size();
		long long style = 0;
		o.en("style", "InputStyle", style);
		InputOption opt = style == 1 ? InputOption::Spacious() : InputOption::Default();
		o.flag("password", st->password);
		o.flag("multiline", st->multiline);
		o.flag("insert", st->insert);
		Value f;
		if (o.fnc("on_change", f))
			opt.on_change = callback(f);
		if (o.fnc("on_enter", f))
			opt.on_enter = callback(f);
		if (o.fnc("transform", f)) {
			Value tf = f;
			opt.transform = [tf](InputState s) -> Element {
				Value r = safeCall(tf, {fieldsObject(inputStateClass, {{"element", wrapElement(s.element)}, {"hovered", Value::Bool(s.hovered)}, {"focused", Value::Bool(s.focused)}, {"is_placeholder", Value::Bool(s.is_placeholder)}})});
				return isInstanceOf(r, "Element") || r.type == ValueType::STRING ? elementOf(r, "transform", 0, 0) : s.element;
			};
		}
		o.done("password, multiline, insert, on_change, on_enter, style, transform");
		opt.content = &st->text;
		opt.placeholder = &st->placeholder;
		opt.password = &st->password;
		opt.multiline = &st->multiline;
		opt.insert = &st->insert;
		opt.cursor_position = &st->cursor;
		return finish(h, Input(opt));
	});
	// entries and the selected one, checked at construction
	auto listArgs = [](Args &a, State *st, const char *fn) {
		st->entries = stringsOf(a.v(0));
		long long sel = a.has(1) ? a.i(1) : 0;
		if (sel < 0 || (!st->entries.empty() && (size_t)sel >= st->entries.size()) || (st->entries.empty() && sel != 0))
			throw IndexError(std::string(fn) + ": selected " + std::to_string(sel) + " out of range (" + std::to_string(st->entries.size()) + " entries)", a.line, a.col);
		st->selected = st->focused = (int)sel;
	};
	auto listOptions = [](Opts &o, std::function<void()> &onChange, std::function<Element(const EntryState &)> &transform) {
		Value f;
		if (o.fnc("on_change", f))
			onChange = callback(f);
		if (o.fnc("transform", f))
			transform = entryTransform(f);
	};
	Class &Mn = sub("Menu", "A list to pick one entry from with the arrow keys or the mouse.");
	Class *mnp = &Mn;
	Mn.ctor({{"entries", "list[str]"}, {"selected?", "int"}, {"options?", "dict"}, {"%style", "MenuStyle"}, {"%on_change", T_ACTION}, {"%on_enter", T_ACTION}, {"%transform", "function[(EntryState) -> " T_SHOWN "]"}, {"%direction", "Direction"}, {"%prefix", "function[() -> " T_SHOWN "]"}, {"%infix", "function[() -> " T_SHOWN "]"}, {"%postfix", "function[() -> " T_SHOWN "]"}, {"%foreground_colors", "list[" T_COLOR "]"}, {"%background_colors", "list[" T_COLOR "]"}, {"%underline", "bool"}, {"%underline_color", T_COLOR}, {"%underline_color_inactive", T_COLOR}, {"%animation_seconds", "num"}, {"%easing", "Easing"}, {"%leader_easing", "Easing"}, {"%follower_easing", "Easing"}}, "A menu. options: \"style\" (MenuStyle: VERTICAL default, HORIZONTAL, VERTICAL_ANIMATED, HORIZONTAL_ANIMATED, TOGGLE), \"on_change\" (the selection moved), \"on_enter\" (Return was pressed), \"transform\" (draws one entry from an EntryState), \"direction\" (Direction), \"prefix\", \"infix\", \"postfix\" (functions that return an Element put before the entries, between two entries, after them), \"foreground_colors\" and \"background_colors\" ([inactive, active], faded between), and the moving underline: \"underline\" (bool), \"underline_color\", \"underline_color_inactive\", \"animation_seconds\", \"easing\" (Easing), \"leader_easing\", \"follower_easing\" (Easing).", [mnp, listArgs, listOptions](Args &a) -> void * {
		Opts o(a, 2, "Tui.Menu");
		HolderP h = holder(mnp);
		State *st = h->st.get();
		listArgs(a, st, "Tui.Menu");
		long long style = 0, dir = 0, ease = 0;
		o.en("style", "MenuStyle", style);
		MenuOption opt = style == 0 ? MenuOption::Vertical() : style == 1 ? MenuOption::Horizontal() : style == 2 ? MenuOption::VerticalAnimated() : style == 3 ? MenuOption::HorizontalAnimated() : MenuOption::Toggle();
		listOptions(o, opt.on_change, opt.entries_option.transform);
		Value f;
		if (o.fnc("on_enter", f))
			opt.on_enter = callback(f);
		if (o.en("direction", "Direction", dir))
			opt.direction = directionOf(dir);
		o.col("underline_color", opt.underline.color_active);
		o.col("underline_color_inactive", opt.underline.color_inactive);
		double secs;
		if (o.num("animation_seconds", secs)) {
			if (secs < 0)
				throw ValueError("Tui.Menu: animation_seconds must not be negative", a.line, a.col);
			opt.underline.SetAnimationDuration(animation::Duration((float)secs));
		}
		if (o.en("easing", "Easing", ease))
			opt.underline.SetAnimationFunction(easingOf(ease));
		long long lead = 0, follow = 0;
		bool hasLead = o.en("leader_easing", "Easing", lead), hasFollow = o.en("follower_easing", "Easing", follow);
		if (hasLead || hasFollow)
			opt.underline.SetAnimationFunction(easingOf(hasLead ? lead : 3), easingOf(hasFollow ? follow : 3));
		o.flag("underline", opt.underline.enabled);
		if (o.fnc("prefix", f))
			opt.elements_prefix = elementMaker(f);
		if (o.fnc("infix", f))
			opt.elements_infix = elementMaker(f);
		if (o.fnc("postfix", f))
			opt.elements_postfix = elementMaker(f);
		entryColors(o, opt.entries_option.animated_colors, a);
		o.done("style, on_change, on_enter, transform, direction, underline, underline_color, underline_color_inactive, animation_seconds, easing, leader_easing, follower_easing, prefix, infix, postfix, foreground_colors, background_colors");
		opt.entries = &st->entries;
		opt.selected = &st->selected;
		opt.focused_entry = &st->focused;
		return finish(h, Menu(opt));
	});
	Class &Me = sub("MenuEntry", "One entry to put in a Vertical or Horizontal, for a menu built by hand (with separators or other components between the entries).");
	Class *mep = &Me;
	Me.ctor({{"label", "str"}, {"options?", "dict"}, {"%transform", "function[(EntryState) -> " T_SHOWN "]"}, {"%foreground_colors", "list[" T_COLOR "]"}, {"%background_colors", "list[" T_COLOR "]"}}, "One entry. options: \"transform\" (draws it from an EntryState), \"foreground_colors\" and \"background_colors\" ([inactive, active]).", [mep](Args &a) -> void * {
		Opts o(a, 1, "Tui.MenuEntry");
		HolderP h = holder(mep);
		h->st->label = a.s(0);
		MenuEntryOption opt;
		Value f;
		if (o.fnc("transform", f))
			opt.transform = entryTransform(f);
		entryColors(o, opt.animated_colors, a);
		o.done("transform, foreground_colors, background_colors");
		opt.label = &h->st->label;
		return finish(h, MenuEntry(opt));
	});
	Class &Rb = sub("Radiobox", "A list of round boxes, one of them marked.");
	Class *rbp = &Rb;
	Rb.ctor({{"entries", "list[str]"}, {"selected?", "int"}, {"options?", "dict"}, {"%on_change", T_ACTION}, {"%transform", "function[(EntryState) -> " T_SHOWN "]"}}, "A radio box. options: \"on_change\", \"transform\" (draws one entry from an EntryState).", [rbp, listArgs, listOptions](Args &a) -> void * {
		Opts o(a, 2, "Tui.Radiobox");
		HolderP h = holder(rbp);
		State *st = h->st.get();
		listArgs(a, st, "Tui.Radiobox");
		RadioboxOption opt = RadioboxOption::Simple();
		listOptions(o, opt.on_change, opt.transform);
		o.done("on_change, transform");
		opt.entries = &st->entries;
		opt.selected = &st->selected;
		opt.focused_entry = &st->focused;
		return finish(h, Radiobox(opt));
	});
	Class &Dd = sub("Dropdown", "A closed line showing the picked entry, which opens into a list.");
	Class *ddp = &Dd;
	Dd.ctor({{"entries", "list[str]"}, {"selected?", "int"}, {"options?", "dict"}, {"%on_change", T_ACTION}, {"%open", "bool"}, {"%transform", "function[(bool, Element, Element) -> " T_SHOWN "]"}}, "A dropdown. options: \"on_change\", \"open\" (start open), \"transform\" (a function that draws it from (open, title Element, list Element)).", [ddp, listArgs](Args &a) -> void * {
		Opts o(a, 2, "Tui.Dropdown");
		HolderP h = holder(ddp);
		State *st = h->st.get();
		listArgs(a, st, "Tui.Dropdown");
		DropdownOption opt;
		o.flag("open", st->flag);
		Value f;
		if (o.fnc("on_change", f))
			opt.radiobox.on_change = callback(f);
		if (o.fnc("transform", f)) {
			Value tf = f;
			opt.transform = [tf](bool open, Element title, Element list) -> Element {
				Element fallback = open ? vbox({title, list}) : title;
				Value r = safeCall(tf, {Value::Bool(open), wrapElement(title), wrapElement(list)});
				return isInstanceOf(r, "Element") || r.type == ValueType::STRING ? elementOf(r, "transform", 0, 0) : fallback;
			};
		}
		o.done("on_change, open, transform");
		opt.open = &st->flag;
		opt.checkbox.checked = &st->flag; // v7 takes the open state from here
		opt.radiobox.entries = &st->entries;
		opt.radiobox.selected = &st->selected;
		opt.radiobox.focused_entry = &st->focused;
		return finish(h, Dropdown(opt));
	});
	Class &Tg = sub("Toggle", "The entries on one line, one of them picked: a switch between a few choices.");
	Class *tgp = &Tg;
	Tg.ctor({{"entries", "list[str]"}, {"selected?", "int"}}, "A toggle.", [tgp, listArgs](Args &a) -> void * {
		HolderP h = holder(tgp);
		listArgs(a, h->st.get(), "Tui.Toggle");
		return finish(h, Toggle(&h->st->entries, &h->st->selected));
	});
	Class &Sl = sub("Slider", "A bar the user moves with the arrow keys or the mouse.");
	Class *slp = &Sl;
	Sl.ctor({{"value", "num"}, {"min", "num"}, {"max", "num"}, {"step?", "num"}, {"options?", "dict"}, {"%direction", "Direction"}, {"%color_active", T_COLOR}, {"%color_inactive", T_COLOR}, {"%on_change", T_ACTION}}, "A slider. With int arguments the value is an int, else a float. step defaults to a 20th of the range. options: \"direction\" (Direction, default RIGHT), \"color_active\", \"color_inactive\", \"on_change\".", [slp](Args &a) -> void * {
		Opts o(a, 4, "Tui.Slider");
		HolderP h = holder(slp);
		State *st = h->st.get();
		st->isInt = a.v(0).type == ValueType::INT && a.v(1).type == ValueType::INT && a.v(2).type == ValueType::INT && (!a.has(3) || a.v(3).type == ValueType::INT);
		if (st->isInt) {
			small(a, 0, 3, "Tui.Slider");
			if (a.has(3))
				small(a, 3, 4, "Tui.Slider");
		}
		if (a.f(1) >= a.f(2))
			throw ValueError("Tui.Slider: min must be less than max", a.line, a.col);
		if (a.f(0) < a.f(1) || a.f(0) > a.f(2))
			throw ValueError("Tui.Slider: value must be from min to max", a.line, a.col);
		if (a.has(3) && a.f(3) <= 0)
			throw ValueError("Tui.Slider: step must be greater than 0", a.line, a.col);
		st->lo = a.f(1);
		st->hi = a.f(2);
		long long dir = 3;
		o.en("direction", "Direction", dir);
		Color active = Color::White, inactive = Color::GrayDark;
		o.col("color_active", active);
		o.col("color_inactive", inactive);
		Value f;
		std::function<void()> onChange;
		if (o.fnc("on_change", f))
			onChange = callback(f);
		o.done("direction, color_active, color_inactive, on_change");
		Direction d = directionOf(dir);
		if (st->isInt) {
			st->ival = (int)a.i(0);
			SliderOption<int> opt;
			opt.value = &st->ival;
			opt.min = (int)a.i(1);
			opt.max = (int)a.i(2);
			opt.increment = a.has(3) ? (int)a.i(3) : std::max(1, (int)((a.i(2) - a.i(1)) / 20));
			opt.direction = d;
			opt.color_active = active;
			opt.color_inactive = inactive;
			opt.on_change = onChange;
			return finish(h, Slider(opt));
		}
		st->fval = (float)a.f(0);
		SliderOption<float> opt;
		opt.value = &st->fval;
		opt.min = (float)a.f(1);
		opt.max = (float)a.f(2);
		opt.increment = a.has(3) ? (float)a.f(3) : (float)((a.f(2) - a.f(1)) / 20);
		opt.direction = d;
		opt.color_active = active;
		opt.color_inactive = inactive;
		opt.on_change = onChange;
		return finish(h, Slider(opt));
	});
	Class &Rs = sub("ResizableSplit", "Two components with a divider the user drags with the mouse.");
	Class *rsp = &Rs;
	Rs.ctor({{"main", "Component"}, {"back", "Component"}, {"side", "Direction"}, {"size?", "int"}, {"options?", "dict"}, {"%min", "num"}, {"%max", "num"}, {"%separator", "function[() -> " T_SHOWN "]"}}, "main sits on side (Direction.LEFT, RIGHT, UP, DOWN) and is size cells big (default 20 across, 10 down). options: \"min\", \"max\" (limits of size), \"separator\" (a function that returns the divider Element).", [rsp](Args &a) -> void * {
		Opts o(a, 4, "Tui.ResizableSplit");
		HolderP h = holder(rsp);
		State *st = h->st.get();
		Direction d = directionOf(a.i(2));
		if (a.has(3) && (a.i(3) < 0 || a.i(3) > 1000000000))
			throw ValueError("Tui.ResizableSplit: size must be from 0 to one billion", a.line, a.col);
		st->size = a.has(3) ? (int)a.i(3) : (d == Direction::Left || d == Direction::Right ? 20 : 10);
		ResizableSplitOption opt;
		opt.main = componentOf(a.v(0), "Tui.ResizableSplit", a.line, a.col);
		opt.back = componentOf(a.v(1), "Tui.ResizableSplit", a.line, a.col);
		opt.direction = d;
		opt.main_size = &st->size;
		double n;
		if (o.num("min", n))
			opt.min = (int)n;
		if (o.num("max", n))
			opt.max = (int)n;
		Value f;
		if (o.fnc("separator", f)) {
			Value sf = f;
			opt.separator_func = [sf]() -> Element {
				Value r = safeCall(sf, {});
				return isInstanceOf(r, "Element") || r.type == ValueType::STRING ? elementOf(r, "separator", 0, 0) : separator();
			};
		}
		o.done("min, max, separator");
		return finish(h, ResizableSplit(opt));
	});
	Class &Co = sub("Collapsible", "A line with a label that shows or hides the child when the user activates it.");
	Class *cop = &Co;
	Co.ctor({{"label", "str"}, {"child", "Component"}, {"open?", "bool"}}, "A collapsible, closed unless open is true.", [cop](Args &a) -> void * {
		HolderP h = holder(cop);
		h->st->label = a.s(0);
		h->st->flag = a.has(2) && a.b(2);
		return finish(h, Collapsible(&h->st->label, componentOf(a.v(1), "Tui.Collapsible", a.line, a.col), &h->st->flag));
	});
	Class &My = sub("Maybe", "A component shown and active only while a condition holds.");
	Class *myp = &My;
	My.ctor({{"child", "Component"}, {"shown", "bool | function[() -> bool]"}}, "The child, shown and active only while shown is true. shown is a bool (change it with set_shown) or a function called at every draw.", [myp](Args &a) -> void * {
		HolderP h = holder(myp);
		Component child = componentOf(a.v(0), "Tui.Maybe", a.line, a.col);
		if (a.v(1).type == ValueType::BOOL) {
			h->st->flag = a.b(1);
			return finish(h, Maybe(child, &h->st->flag));
		}
		Value f = a.v(1);
		h->st->byFunction = true;
		return finish(h, Maybe(child, [f] {
			Value r = safeCall(f, {});
			return r.type == ValueType::BOOL && r.asBool();
		}));
	});
	Class &Md = sub("Modal", "A page with a dialog drawn over it.");
	Class *mdp = &Md;
	Md.ctor({{"main", "Component"}, {"dialog", "Component"}, {"shown?", "bool"}}, "main, with dialog drawn centered over it and taking all events while shown is true (change it with set_shown).", [mdp](Args &a) -> void * {
		HolderP h = holder(mdp);
		h->st->flag = a.has(2) && a.b(2);
		return finish(h, Modal(componentOf(a.v(0), "Tui.Modal", a.line, a.col), componentOf(a.v(1), "Tui.Modal", a.line, a.col), &h->st->flag));
	});
	Class &Hv = sub("Hoverable", "A component that knows when the mouse is over it.");
	Class *hvp = &Hv;
	Hv.ctor({{"child", "Component"}, {"on_change?", "function[(bool) -> None]"}}, "The child, with knowledge of the mouse being over it: read it with is_hovered(), or get on_change(bool) at every change.", [hvp](Args &a) -> void * {
		HolderP h = holder(hvp);
		Component child = componentOf(a.v(0), "Tui.Hoverable", a.line, a.col);
		std::shared_ptr<State> st = h->st;
		Value f = a.has(1) ? a.v(1) : Value::None();
		bool has = a.has(1);
		return finish(h, Hoverable(child, [st, f, has](bool over) {
			st->hover = over;
			if (has)
				safeCall(f, {Value::Bool(over)});
		}));
	});
	Class &Fw = sub("FloatingWindow", "A window the user can drag and resize with the mouse; put several in a Stacked.");
	Class *fwp = &Fw;
	Fw.ctor({{"inner", "Component"}, {"options?", "dict"}, {"%title", "str"}, {"%left", "num"}, {"%top", "num"}, {"%width", "num"}, {"%height", "num"}, {"%resize_left", "bool"}, {"%resize_right", "bool"}, {"%resize_top", "bool"}, {"%resize_down", "bool"}, {"%render", "function[(WindowState) -> " T_SHOWN "]"}}, "A window around inner. options: \"title\", \"left\", \"top\", \"width\", \"height\" (cells), \"resize_left\", \"resize_right\", \"resize_top\", \"resize_down\" (bools, default true), \"render\" (a function that draws it from a WindowState).", [fwp](Args &a) -> void * {
		Opts o(a, 1, "Tui.FloatingWindow");
		HolderP h = holder(fwp);
		State *st = h->st.get();
		WindowOptions opt;
		opt.inner = componentOf(a.v(0), "Tui.FloatingWindow", a.line, a.col);
		Value t;
		if (o.take("title", t)) {
			if (t.type != ValueType::STRING)
				throw TypeError("Tui.FloatingWindow: option \"title\" must be a str", a.line, a.col);
			st->label = t.asString();
		}
		double n;
		if (o.num("left", n)) st->left = (int)n;
		if (o.num("top", n)) st->top = (int)n;
		if (o.num("width", n)) st->width = (int)n;
		if (o.num("height", n)) st->height = (int)n;
		if (st->width < 1 || st->height < 1)
			throw ValueError("Tui.FloatingWindow: width and height must be at least 1", a.line, a.col);
		bool b;
		if (o.flag("resize_left", b)) opt.resize_left = b;
		if (o.flag("resize_right", b)) opt.resize_right = b;
		if (o.flag("resize_top", b)) opt.resize_top = b;
		if (o.flag("resize_down", b)) opt.resize_down = b;
		Value f;
		if (o.fnc("render", f)) {
			Value rf = f;
			opt.render = [rf](const WindowRenderState &s) -> Element {
				Value r = safeCall(rf, {fieldsObject(windowStateClass, {{"inner", wrapElement(s.inner)}, {"title", Value::String(s.title)}, {"active", Value::Bool(s.active)}, {"drag", Value::Bool(s.drag)}, {"resize", Value::Bool(s.resize)}, {"hover_left", Value::Bool(s.hover_left)}, {"hover_right", Value::Bool(s.hover_right)}, {"hover_top", Value::Bool(s.hover_top)}, {"hover_down", Value::Bool(s.hover_down)}})});
				return isInstanceOf(r, "Element") || r.type == ValueType::STRING ? elementOf(r, "render", 0, 0) : window(text(s.title), s.inner);
			};
		}
		o.done("title, left, top, width, height, resize_left, resize_right, resize_top, resize_down, render");
		opt.title = &st->label;
		opt.left = &st->left;
		opt.top = &st->top;
		opt.width = &st->width;
		opt.height = &st->height;
		return finish(h, Window(opt));
	});
	sub("Renderer", "A component drawn by a y-- function.").ctor({{"draw", "function[() -> " T_SHOWN "] | function[(bool) -> " T_SHOWN "]"}, {"child?", "Component"}}, "With a child: draw() returns the Element (usually built around child.render()), and the child gets the events. Without: draw(focused) returns the Element, and the component can take the focus.", [](Args &a) -> void * {
		Value f = a.v(0);
		if (a.has(1))
			return new Component(Renderer(componentOf(a.v(1), "Tui.Renderer", a.line, a.col), [f]() -> Element {
				Value r = safeCall(f, {});
				return isInstanceOf(r, "Element") || r.type == ValueType::STRING ? elementOf(r, "draw", 0, 0) : text("");
			}));
		return new Component(Renderer([f](bool focused) -> Element {
			Value r = safeCall(f, {Value::Bool(focused)});
			return isInstanceOf(r, "Element") || r.type == ValueType::STRING ? elementOf(r, "draw", 0, 0) : text("");
		}));
	});
	sub("CatchEvent", "A component that looks at every event before its child does.").ctor({{"child", "Component"}, {"handler", "function[(Event) -> bool]"}}, "The child, with handler(event) asked first about every event: true means the event is used up, false passes it on to the child.", [](Args &a) -> void * {
		Value f = a.v(1);
		return new Component(CatchEvent(componentOf(a.v(0), "Tui.CatchEvent", a.line, a.col), [f](Event e) {
			Value r = safeCall(f, {wrapEvent(e)});
			return r.type == ValueType::BOOL && r.asBool();
		}));
	});
	sub("Custom", "A component whose behaviour is written in y--.").ctor({{"parts?", "dict"}, {"%render", "function[(bool) -> " T_SHOWN "]"}, {"%event", "function[(Event) -> bool]"}, {"%animation", "function[(float) -> None]"}, {"%focusable", "bool"}, {"%children", "list[Component]"}}, "parts: \"render\" (a function (focused) that returns the Element), \"event\" (a function (event) that returns true when it used the event), \"animation\" (a function (seconds) called while an animation runs), \"focusable\" (default true), \"children\" (a list of components that get the events the event function leaves).", [](Args &a) -> void * {
		Opts o(a, 0, "Tui.Custom");
		auto cst = std::make_shared<Custom>();
		cst->hasRender = o.fnc("render", cst->render);
		cst->hasEvent = o.fnc("event", cst->event);
		cst->hasAnim = o.fnc("animation", cst->anim);
		o.flag("focusable", cst->focusable);
		Value kids;
		if (o.take("children", kids)) {
			if (kids.type != ValueType::LIST)
				throw TypeError("Tui.Custom: \"children\" must be a list of components", a.line, a.col);
			for (const auto &k : componentsOf(kids, "Tui.Custom", a.line, a.col))
				cst->Add(k);
		}
		o.done("render, event, animation, focusable, children");
		return new Component(cst);
	});

	// ---- every component
	C.method("render", {}, "Element", "What the component looks like now.", [self](Args &a) {
		Component comp = self(a);
		Element e = comp->Render();
		raisePending();
		return wrapElement(keepAlive(e, comp));
	});
	C.method("on_event", {{"event", "Event | Key | str"}}, "bool", "Give the component an event (an Event, a Key member, or a character), as if the user had made it. True when the component used it.", [self](Args &a) {
		bool used = self(a)->OnEvent(eventOf(a.v(0), "Tui.Component.on_event", a.line, a.col));
		raisePending();
		return Value::Bool(used);
	});
	C.method("styled", {{"style", T_STYLE}}, "Component", "The same component, drawn through a style: a Style member, or a function from Element to Element.", [self](Args &a) {
		return wrapComponent(self(a) | ElementDecorator(decoratorOf(a.v(0), "Tui.Component.styled", a.line, a.col)));
	});
	C.method("add", {{"child", "Component"}}, "None", "Add a child at the end.", [self](Args &a) {
		Component child = componentOf(a.v(0), "Tui.Component.add", a.line, a.col);
		if (child == self(a) || child == targetOf(self(a)))
			throw ValueError("Tui.Component.add: a component cannot be its own child", a.line, a.col);
		// a component below the child cannot take it in: the tree would loop
		Component target = targetOf(self(a));
		for (ComponentBase *p = target.get(); p; p = p->Parent())
			if (p == child.get() || p == targetOf(child).get())
				throw ValueError("Tui.Component.add: the component is an ancestor of this one", a.line, a.col);
		target->Add(child);
		return Value::None();
	});
	C.method("detach", {}, "None", "Take the component out of its parent.", [self](Args &a) {
		self(a)->Detach();
		return Value::None();
	});
	C.method("detach_all_children", {}, "None", "Remove every child.", [self](Args &a) {
		targetOf(self(a))->DetachAllChildren();
		return Value::None();
	});
	C.method("child_count", {}, "int", "Number of children.", [self](Args &a) { return Value::Int((long long)targetOf(self(a))->ChildCount()); });
	C.method("child_at", {{"index", "int"}}, "Component", "One child.", [self](Args &a) {
		Component c = targetOf(self(a));
		checkIndex(a, a.i(0), c->ChildCount(), "Tui.Component.child_at", "index");
		return wrapComponent(c->ChildAt((size_t)a.i(0)));
	});
	C.method("index", {}, "int", "The component's position among its parent's children, or -1 without a parent.", [self](Args &a) { return Value::Int(self(a)->Parent() ? self(a)->Index() : -1); });
	C.method("is_active", {}, "bool", "True when the component is the one its parent passes events to.", [self](Args &a) { return Value::Bool(self(a)->Active()); });
	C.method("is_focused", {}, "bool", "True when the component has the keyboard focus (it and all its ancestors are active).", [self](Args &a) { return Value::Bool(self(a)->Focused()); });
	C.method("is_focusable", {}, "bool", "True when the component can take the focus.", [self](Args &a) { return Value::Bool(self(a)->Focusable()); });
	C.method("take_focus", {}, "None", "Give the keyboard focus to this component.", [self](Args &a) {
		self(a)->TakeFocus();
		return Value::None();
	});
	C.method("set_active_child", {{"child", "Component"}}, "None", "Make a child the one that gets the events.", [self](Args &a) {
		Component t = targetOf(self(a)), child = componentOf(a.v(0), "Tui.Component.set_active_child", a.line, a.col);
		bool found = false;
		for (size_t i = 0; i < t->ChildCount(); i++)
			found = found || t->ChildAt(i) == child;
		if (!found)
			throw ValueError("Tui.Component.set_active_child: the component is not a child of this one", a.line, a.col);
		t->SetActiveChild(child);
		return Value::None();
	});
	C.method("active_child", {}, "Component | None", "The child that gets the events, or None.", [self](Args &a) {
		Component c = targetOf(self(a))->ActiveChild();
		return c ? wrapComponent(c) : Value::None();
	});
	C.method("animate", {{"seconds", "float"}}, "None", "Advance the component's animations by a time, as the application does between frames.", [self](Args &a) {
		if (a.f(0) < 0)
			throw ValueError("Tui.Component.animate: seconds must not be negative", a.line, a.col);
		animation::Params p{animation::Duration((float)a.f(0))};
		self(a)->OnAnimation(p);
		raisePending();
		return Value::None();
	});

	// ---- the value of a component, by class
	In.method("text", {}, "str", "What the input holds.", [](Args &a) { return Value::String(stateOf(a)->text); });
	In.method("set_text", {{"text", "str"}}, "None", "Replace what the input holds; the cursor goes to the end.", [](Args &a) {
		State *st = stateOf(a);
		st->text = a.s(0);
		st->cursor = (int)st->text.size();
		return Value::None();
	});
	In.method("cursor", {}, "int", "The cursor, as a byte position in the text.", [](Args &a) { return Value::Int(stateOf(a)->cursor); });
	In.method("set_cursor", {{"position", "int"}}, "None", "Move the cursor.", [](Args &a) {
		State *st = stateOf(a);
		if (a.i(0) < 0 || a.i(0) > (long long)st->text.size())
			throw ValueError("Tui.Input.set_cursor: position must be from 0 to " + std::to_string(st->text.size()), a.line, a.col);
		st->cursor = (int)a.i(0);
		return Value::None();
	});
	In.method("placeholder", {}, "str", "The faint text an empty input shows.", [](Args &a) { return Value::String(stateOf(a)->placeholder); });
	In.method("set_placeholder", {{"text", "str"}}, "None", "Change the faint text an empty input shows.", [](Args &a) {
		stateOf(a)->placeholder = a.s(0);
		return Value::None();
	});
	In.method("is_password", {}, "bool", "Whether the text is shown as stars.", [](Args &a) { return Value::Bool(stateOf(a)->password); });
	In.method("set_password", {{"on", "bool"}}, "None", "Show the text as stars, or as it is.", [](Args &a) {
		stateOf(a)->password = a.b(0);
		return Value::None();
	});
	Cb.method("checked", {}, "bool", "Whether the box is ticked.", [](Args &a) { return Value::Bool(stateOf(a)->flag); });
	Cb.method("set_checked", {{"on", "bool"}}, "None", "Tick or clear the box.", [](Args &a) {
		stateOf(a)->flag = a.b(0);
		return Value::None();
	});
	for (Class *k : {btp, &Cb, mep, cop, fwp}) {
		const char *what = k == fwp ? "title" : "label";
		k->method(k == fwp ? "title" : "label", {}, "str", std::string("The ") + what + ".", [](Args &a) { return Value::String(stateOf(a)->label); });
		k->method(k == fwp ? "set_title" : "set_label", {{"text", "str"}}, "None", std::string("Change the ") + what + ".", [](Args &a) {
			stateOf(a)->label = a.s(0);
			return Value::None();
		});
	}
	for (Class *k : {mnp, rbp, ddp, tgp, Vertical, Horizontal, Tab}) {
		bool list = k == mnp || k == rbp || k == ddp || k == tgp;
		std::string fn = "Tui." + k->name() + ".set_selected";
		k->method("selected", {}, "int", list ? "The index of the picked entry." : "The index of the active child.", [](Args &a) { return Value::Int(stateOf(a)->selected); });
		k->method("set_selected", {{"index", "int"}}, "None", list ? "Pick an entry." : "Make a child active.", [fn](Args &a) {
			State *st = stateOf(a);
			size_t n = st->entries.empty() ? targetOf(*a.handle<Component>())->ChildCount() : st->entries.size();
			checkIndex(a, a.i(0), n, fn.c_str(), "index");
			st->selected = st->focused = (int)a.i(0);
			return Value::None();
		});
	}
	for (Class *k : {mnp, rbp, ddp, tgp}) {
		k->method("entries", {}, "list[str]", "The entries.", [](Args &a) {
			std::vector<Value> out;
			for (const auto &e : stateOf(a)->entries)
				out.push_back(Value::String(e));
			return Value::List(out);
		});
		k->method("set_entries", {{"entries", "list[str]"}}, "None", "Replace the entries; the selection is kept when it still fits, else it goes to the last entry.", [](Args &a) {
			State *st = stateOf(a);
			st->entries = stringsOf(a.v(0));
			int last = std::max(0, (int)st->entries.size() - 1);
			st->selected = std::min(st->selected, last);
			st->focused = std::min(st->focused, last);
			return Value::None();
		});
	}
	Sl.method("value", {}, "num", "The value of the slider.", [](Args &a) {
		State *st = stateOf(a);
		return st->isInt ? Value::Int(st->ival) : Value::Float(st->fval);
	});
	Sl.method("set_value", {{"value", "num"}}, "None", "Set the value of the slider (from min to max).", [](Args &a) {
		State *st = stateOf(a);
		if (a.f(0) < st->lo || a.f(0) > st->hi)
			{
			char range[80];
			snprintf(range, sizeof range, "%g to %g", st->lo, st->hi);
			throw ValueError(std::string("Tui.Slider.set_value: value must be from ") + range, a.line, a.col);
		}
		st->ival = (int)a.f(0);
		st->fval = (float)a.f(0);
		return Value::None();
	});
	for (Class *k : {cop, ddp}) {
		k->method("is_open", {}, "bool", "Whether it is open.", [](Args &a) { return Value::Bool(stateOf(a)->flag); });
		k->method("set_open", {{"on", "bool"}}, "None", "Open or close it.", [](Args &a) {
			stateOf(a)->flag = a.b(0);
			return Value::None();
		});
	}
	for (Class *k : {myp, mdp}) {
		k->method("is_shown", {}, "bool", k == myp ? "Whether the child is shown (for a Maybe made with a bool)." : "Whether the dialog is shown.", [](Args &a) { return Value::Bool(stateOf(a)->flag); });
		k->method("set_shown", {{"on", "bool"}}, "None", "Show or hide.", [](Args &a) {
			State *st = stateOf(a);
			if (st->byFunction)
				throw TypeError("Tui.Maybe.set_shown: this Maybe is decided by a function, not a bool", a.line, a.col);
			st->flag = a.b(0);
			return Value::None();
		});
	}
	Hv.method("is_hovered", {}, "bool", "Whether the mouse is over the child.", [](Args &a) { return Value::Bool(stateOf(a)->hover); });
	Rs.method("split_size", {}, "int", "The size of the main part, in cells.", [](Args &a) { return Value::Int(stateOf(a)->size); });
	Rs.method("set_split_size", {{"cells", "int"}}, "None", "Move the divider.", [](Args &a) {
		if (a.i(0) < 0 || a.i(0) > 1000000000)
			throw ValueError("Tui.ResizableSplit.set_split_size: cells must be from 0 to one billion", a.line, a.col);
		stateOf(a)->size = (int)a.i(0);
		return Value::None();
	});
	Fw.method("position", {}, "vector[int]", "The <left, top> of the window.", [](Args &a) { return Value::Vector({Value::Int(stateOf(a)->left), Value::Int(stateOf(a)->top)}); });
	Fw.method("size", {}, "vector[int]", "The <width, height> of the window.", [](Args &a) { return Value::Vector({Value::Int(stateOf(a)->width), Value::Int(stateOf(a)->height)}); });
	Fw.method("set_geometry", {{"left", "int"}, {"top", "int"}, {"width", "int"}, {"height", "int"}}, "None", "Move and resize the window.", [](Args &a) {
		State *st = stateOf(a);
		small(a, 0, 4, "Tui.FloatingWindow.set_geometry");
		if (a.i(2) < 1 || a.i(3) < 1)
			throw ValueError("Tui.FloatingWindow.set_geometry: width and height must be at least 1", a.line, a.col);
		st->left = (int)a.i(0);
		st->top = (int)a.i(1);
		st->width = (int)a.i(2);
		st->height = (int)a.i(3);
		return Value::None();
	});

	// ---- animation
	Class &A = m.cls("Animator", "A number that moves from one value to another over a time, along an easing curve. Call advance with the time that passed (from the \"animation\" function of a Custom component).");
	A.resource([](void *p) { delete static_cast<Anim *>(p); });
	A.ctor({{"from", "float"}, {"to", "float"}, {"seconds", "float"}, {"easing?", "Easing"}, {"delay_seconds?", "float"}}, "A value that goes from `from` to `to` in `seconds` (easing default LINEAR), after an optional delay.", [](Args &a) -> void * {
		if (a.f(2) <= 0)
			throw ValueError("Tui.Animator: seconds must be greater than 0", a.line, a.col);
		if (a.has(4) && a.f(4) < 0)
			throw ValueError("Tui.Animator: delay_seconds must not be negative", a.line, a.col);
		auto *an = new Anim;
		std::unique_ptr<Anim> hold(an);
		an->value.reset(new float((float)a.f(0)));
		auto ease = a.has(3) ? easingOf(a.i(3)) : animation::easing::Function(animation::easing::Linear);
		an->animator.reset(new animation::Animator(an->value.get(), (float)a.f(1), animation::Duration((float)a.f(2)), ease, animation::Duration(a.has(4) ? (float)a.f(4) : 0.f)));
		return hold.release();
	});
	A.staticFn("ease", {{"easing", "Easing"}, {"t", "float"}}, "float", "An easing curve at t (0 to 1): how far along a movement is after that share of its time.", [](Args &a) { return Value::Float(easingOf(a.i(0))((float)a.f(1))); });
	A.method("advance", {{"seconds", "float"}}, "float", "Let that much time pass; returns the value now.", [](Args &a) {
		if (a.f(0) < 0)
			throw ValueError("Tui.Animator.advance: seconds must not be negative", a.line, a.col);
		auto *an = a.handle<Anim>();
		animation::Params p{animation::Duration((float)a.f(0))};
		an->animator->OnAnimation(p);
		return Value::Float(*an->value);
	});
	A.method("value", {}, "float", "The value now.", [](Args &a) { return Value::Float(*a.handle<Anim>()->value); });
	A.method("target", {}, "float", "The value it is moving to.", [](Args &a) { return Value::Float(a.handle<Anim>()->animator->to()); });
}
