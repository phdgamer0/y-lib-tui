// Interactive components: buttons, inputs, menus, containers, custom components, and the events that drive them.
// FTXUI binds a component to variables of the program by pointer. Here each component owns that state (in a
// State kept alive by the component itself), and y-- reads and writes it through methods.
#include "tui.hpp"
#include <ftxui/component/animation.hpp>
#include <ftxui/component/component_options.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/component/mouse.hpp>
using namespace ymmlib;
using namespace ftxui;

struct State {
	std::string kind, text, placeholder, label;
	std::vector<std::string> entries;
	int selected = 0, focused = 0, cursor = 0, size = 20, left = 0, top = 0, width = 20, height = 10, ival = 0;
	float fval = 0;
	bool flag = false, hover = false, password = false, multiline = true, insert = true, isInt = true;
};
// a component that keeps the State (and so the memory FTXUI points into) alive, and shows its one child
class Holder : public ComponentBase {
  public:
	std::shared_ptr<State> st = std::make_shared<State>();
};
using HolderP = std::shared_ptr<Holder>;

static Value wrapComponent(Component c) { return componentClass->make(new Component(std::move(c))); }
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
static State *stateOf(Args &a, const char *method, std::initializer_list<const char *> kinds) {
	Component c = *a.handle<Component>();
	auto *h = dynamic_cast<Holder *>(c.get());
	std::string all;
	for (const char *k : kinds) {
		if (h && h->st->kind == k)
			return h->st.get();
		all += std::string(all.empty() ? "" : ", ") + k;
	}
	throw TypeError(std::string("Tui.Component.") + method + ": only for a component made by " + all + (h ? "; this one was made by " + h->st->kind : "; this one keeps no value"), a.line, a.col);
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
		if (out.type != ValueType::FUNCTION && out.type != ValueType::NATIVE_FUNCTION)
			throw TypeError(fn + ": option \"" + k + "\" must be a function", l, c);
		return true;
	}
	bool str(const char *k, std::string &out) {
		Value v;
		if (!take(k, v))
			return false;
		if (v.type != ValueType::STRING)
			throw TypeError(fn + ": option \"" + std::string(k) + "\" must be a str", l, c);
		out = v.asString();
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
		return true;
	}
	bool col(const char *k, Color &out) {
		Value v;
		if (!take(k, v))
			return false;
		out = colorOf(v, fn, l, c);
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
static animation::easing::Function easingOf(const std::string &name, const std::string &fn, int l, int c);
// the look of one entry, drawn by a y-- function: it gets {"label", "state", "active", "focused", "index"}
static std::function<Element(const EntryState &)> entryTransform(const Value &f) {
	return [f](const EntryState &s) -> Element {
		Value r = safeCall(f, {dictOf({{"label", Value::String(s.label)}, {"state", Value::Bool(s.state)}, {"active", Value::Bool(s.active)}, {"focused", Value::Bool(s.focused)}, {"index", Value::Int(s.index)}})});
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
// "foregroundColors" / "backgroundColors": [inactive, active], animated between the two
static void entryColors(Opts &o, AnimatedColorsOption &out, Args &a) {
	for (int bg = 0; bg < 2; bg++) {
		Value v;
		const char *k = bg ? "backgroundColors" : "foregroundColors";
		if (!o.take(k, v))
			continue;
		if (v.type != ValueType::LIST || static_cast<ListObject *>(v.ref.get())->elements.size() != 2)
			throw TypeError(o.fn + ": option \"" + k + "\" must be a list [inactive color, active color]", a.line, a.col);
		auto &e = static_cast<ListObject *>(v.ref.get())->elements;
		(bg ? out.background : out.foreground).Set(colorOf(e[0], o.fn, a.line, a.col), colorOf(e[1], o.fn, a.line, a.col));
	}
}
static HolderP holder(const char *kind) {
	auto h = std::make_shared<Holder>();
	h->st->kind = kind;
	return h;
}
static Value finish(const HolderP &h, Component inner) {
	h->Add(std::move(inner));
	return wrapComponent(h);
}

// ------------------------------------------------------------------------------------------------ events
struct Named {
	const char *name;
	Event event;
};
static const std::vector<Named> &specials() {
	static std::vector<Named> v;
	if (v.empty()) {
		v = {{"ArrowLeft", Event::ArrowLeft}, {"ArrowRight", Event::ArrowRight}, {"ArrowUp", Event::ArrowUp}, {"ArrowDown", Event::ArrowDown},
			  {"ArrowLeftCtrl", Event::ArrowLeftCtrl}, {"ArrowRightCtrl", Event::ArrowRightCtrl}, {"ArrowUpCtrl", Event::ArrowUpCtrl}, {"ArrowDownCtrl", Event::ArrowDownCtrl},
			  {"Backspace", Event::Backspace}, {"Delete", Event::Delete}, {"Return", Event::Return}, {"Escape", Event::Escape}, {"Tab", Event::Tab}, {"TabReverse", Event::TabReverse},
			  {"Insert", Event::Insert}, {"Home", Event::Home}, {"End", Event::End}, {"PageUp", Event::PageUp}, {"PageDown", Event::PageDown},
			  {"F1", Event::F1}, {"F2", Event::F2}, {"F3", Event::F3}, {"F4", Event::F4}, {"F5", Event::F5}, {"F6", Event::F6}, {"F7", Event::F7}, {"F8", Event::F8}, {"F9", Event::F9}, {"F10", Event::F10}, {"F11", Event::F11}, {"F12", Event::F12},
			  {"Custom", Event::Custom}};
#define LETTER(x) \
	v.push_back({"Ctrl" #x, Event::Ctrl##x}); \
	v.push_back({"Alt" #x, Event::Alt##x}); \
	v.push_back({"CtrlAlt" #x, Event::CtrlAlt##x});
		LETTER(A) LETTER(B) LETTER(C) LETTER(D) LETTER(E) LETTER(F) LETTER(G) LETTER(H) LETTER(I) LETTER(J) LETTER(K) LETTER(L) LETTER(M)
		LETTER(N) LETTER(O) LETTER(P) LETTER(Q) LETTER(R) LETTER(S) LETTER(T) LETTER(U) LETTER(V) LETTER(W) LETTER(X) LETTER(Y) LETTER(Z)
#undef LETTER
	}
	return v;
}
static const char *BUTTONS[] = {"left", "middle", "right", "none", "wheelUp", "wheelDown", "wheelLeft", "wheelRight"};
static const char *MOTIONS[] = {"released", "pressed", "moved"};
// the y-- object of an event, with its facts as fields
Value wrapEvent(Event e) {
	Value v = eventClass->make(new Event(e));
	auto &f = static_cast<InstanceObject *>(v.ref.get())->fields;
	std::string name = e.is_character() ? e.character() : e.is_mouse() ? "Mouse" : "";
	if (name.empty())
		for (const auto &n : specials())
			if (n.event == e) {
				name = n.name;
				break;
			}
	f["key"] = Value::String(name);
	f["raw"] = Value::String(e.input()); // the bytes the terminal sent
	f["isCharacter"] = Value::Bool(e.is_character());
	f["isMouse"] = Value::Bool(e.is_mouse());
	if (e.is_mouse()) {
		Mouse &mo = e.mouse();
		f["x"] = Value::Int(mo.x);
		f["y"] = Value::Int(mo.y);
		f["button"] = Value::String(BUTTONS[mo.button]);
		f["motion"] = Value::String(MOTIONS[mo.motion]);
		f["shift"] = Value::Bool(mo.shift);
		f["meta"] = Value::Bool(mo.meta);
		f["control"] = Value::Bool(mo.control);
	}
	return v;
}
Event eventOf(const Value &v, const std::string &fn, int l, int c) {
	if (v.type == ValueType::STRING) { // a key by name, or one character
		std::string s = v.asString();
		for (const auto &n : specials())
			if (s == n.name)
				return n.event;
		if (!s.empty() && Utf8ToGlyphs(s).size() <= 2 && string_width(s) <= 2 && s.find_first_of("\x1b") == std::string::npos && (s.size() == 1 || (unsigned char)s[0] >= 0x80))
			return Event::Character(s);
		throw ValueError(fn + ": unknown key '" + s + "'; use one character, or a name such as \"Return\", \"ArrowUp\", \"Escape\", \"Tab\", \"F1\", \"CtrlC\", \"AltX\"", l, c);
	}
	if (!isInstanceOf(v, "Event"))
		throw TypeError(fn + ": expected an Event or a key name, got " + typeOf(v), l, c);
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

static const std::vector<std::pair<const char *, float (*)(float)>> &easings() {
	using namespace animation::easing;
	static const std::vector<std::pair<const char *, float (*)(float)>> e{
		{"linear", Linear}, {"quadraticIn", QuadraticIn}, {"quadraticOut", QuadraticOut}, {"quadraticInOut", QuadraticInOut}, {"cubicIn", CubicIn}, {"cubicOut", CubicOut}, {"cubicInOut", CubicInOut},
		{"quarticIn", QuarticIn}, {"quarticOut", QuarticOut}, {"quarticInOut", QuarticInOut}, {"quinticIn", QuinticIn}, {"quinticOut", QuinticOut}, {"quinticInOut", QuinticInOut},
		{"sineIn", SineIn}, {"sineOut", SineOut}, {"sineInOut", SineInOut}, {"circularIn", CircularIn}, {"circularOut", CircularOut}, {"circularInOut", CircularInOut},
		{"exponentialIn", ExponentialIn}, {"exponentialOut", ExponentialOut}, {"exponentialInOut", ExponentialInOut}, {"elasticIn", ElasticIn}, {"elasticOut", ElasticOut}, {"elasticInOut", ElasticInOut},
		{"backIn", BackIn}, {"backOut", BackOut}, {"backInOut", BackInOut}, {"bounceIn", BounceIn}, {"bounceOut", BounceOut}, {"bounceInOut", BounceInOut}};
	return e;
}
static animation::easing::Function easingOf(const std::string &name, const std::string &fn, int l, int c) {
	for (const auto &e : easings())
		if (name == e.first)
			return e.second;
	throw ValueError(fn + ": unknown easing '" + name + "'; Tui.easings() lists the names", l, c);
}
struct Anim { // an Animator with the float it drives
	std::unique_ptr<float> value;
	std::unique_ptr<animation::Animator> animator;
};

void registerComponents(Module &m) {
	Class &E = m.cls("Event", "A key press or a mouse action. Fields: raw (the bytes the terminal sent), key (the character, or a name such as \"Return\", \"ArrowUp\", \"CtrlC\"; \"Mouse\" for the mouse; \"\" for anything else), isCharacter, isMouse; for the mouse also x, y, button (\"left\", \"middle\", \"right\", \"none\", \"wheelUp\", \"wheelDown\", \"wheelLeft\", \"wheelRight\"), motion (\"pressed\", \"released\", \"moved\"), shift, meta, control.");
	eventClass = &E;
	E.resource([](void *p) { delete static_cast<Event *>(p); });
	m.fn("key", {{"name", "str"}}, "Event", "The event of a key: one character (\"a\", \"é\"), or a name: \"Return\", \"Escape\", \"Tab\", \"TabReverse\", \"Backspace\", \"Delete\", \"Insert\", \"Home\", \"End\", \"PageUp\", \"PageDown\", \"ArrowUp\" (also Down, Left, Right, each with a Ctrl form such as \"ArrowUpCtrl\"), \"F1\" to \"F12\", \"CtrlA\" to \"CtrlZ\", \"AltA\" to \"AltZ\", \"CtrlAltA\" to \"CtrlAltZ\", \"Custom\".", [](Args &a) {
		return wrapEvent(eventOf(a.v(0), "Tui.key", a.line, a.col));
	});
	m.fn("mouse", {{"x", "int"}, {"y", "int"}, {"button?", "str"}, {"motion?", "str"}, {"shift?", "bool"}, {"meta?", "bool"}, {"control?", "bool"}}, "Event", "A mouse event at a cell: button default \"left\", motion default \"pressed\".", [](Args &a) {
		Mouse mo;
		mo.x = (int)a.i(0);
		mo.y = (int)a.i(1);
		std::string b = a.has(2) ? a.s(2) : "left", mt = a.has(3) ? a.s(3) : "pressed";
		int bi = -1, mi = -1;
		for (int i = 0; i < 8; i++)
			if (b == BUTTONS[i])
				bi = i;
		for (int i = 0; i < 3; i++)
			if (mt == MOTIONS[i])
				mi = i;
		if (bi < 0)
			throw ValueError("Tui.mouse: unknown button '" + b + "'", a.line, a.col);
		if (mi < 0)
			throw ValueError("Tui.mouse: unknown motion '" + mt + "', use \"pressed\", \"released\" or \"moved\"", a.line, a.col);
		mo.button = (Mouse::Button)bi;
		mo.motion = (Mouse::Motion)mi;
		mo.shift = a.has(4) && a.b(4);
		mo.meta = a.has(5) && a.b(5);
		mo.control = a.has(6) && a.b(6);
		return wrapEvent(Event::Mouse("", mo));
	});
	E.method("isKey", {{"key", "str | Event"}}, "bool", "True when this is the event of that key.", [](Args &a) { return Value::Bool(*a.handle<Event>() == eventOf(a.v(0), "Tui.Event.isKey", a.line, a.col)); });
	E.method("describe", {}, "str", "A text that says what the event is, for logs.", [](Args &a) { return Value::String(a.handle<Event>()->DebugString()); });

	Class &C = m.cls("Component", "Something the user can act on: it draws itself and reacts to events. A component made here owns its value; read and change it with the methods named for its kind (text for an input, checked for a checkbox, selected for a menu, value for a slider, ...).");
	componentClass = &C;
	C.resource([](void *p) { delete static_cast<Component *>(p); });
	auto self = [](Args &a) { return *a.handle<Component>(); };

	// ---- containers
	auto container = [&m](const char *name, const char *doc, int kind) {
		std::string fn = std::string("Tui.") + name;
		std::vector<Param> ps{{"children", "list[Component]"}};
		if (kind != 3)
			ps.push_back({"selected?", "int"});
		m.fn(name, ps, "Component", doc, [fn, name, kind](Args &a) {
			HolderP h = holder(name);
			if (kind != 3 && a.has(1))
				h->st->selected = (int)a.i(1);
			Components cs = componentsOf(a.v(0), fn, a.line, a.col);
			return finish(h, kind == 0 ? Container::Vertical(cs, &h->st->selected) : kind == 1 ? Container::Horizontal(cs, &h->st->selected) : kind == 2 ? Container::Tab(cs, &h->st->selected) : Container::Stacked(cs));
		});
	};
	container("vertical", "The children one under the other; the arrow keys Up and Down (and Tab) move between them. selected is the child that has the focus.", 0);
	container("horizontal", "The children side by side; the arrow keys Left and Right (and Tab) move between them.", 1);
	container("tab", "Only the selected child is shown and gets the events: the pages of a tab view. Change the page with setSelected.", 2);
	container("stacked", "The children on top of each other, the first one in front and first to get the events: for floating windows.", 3);

	// ---- widgets
	m.fn("button", {{"label", "str"}, {"onClick", "function"}, {"options?", "dict"}}, "Component", "A button; onClick() runs on Return or a mouse click. options: \"style\" (\"simple\" default, \"ascii\", \"border\", \"animated\"), for the animated style the colors \"background\", \"foreground\", \"backgroundActive\", \"foregroundActive\"; \"transform\" (a function that draws the button from {\"label\", \"state\", \"active\", \"focused\", \"index\"}).", [](Args &a) {
		Opts o(a, 2, "Tui.button");
		HolderP h = holder("button");
		h->st->label = a.s(0);
		std::string style = "simple";
		o.str("style", style);
		Color bg, fg, bga, fga;
		bool hasBg = o.col("background", bg), hasFg = o.col("foreground", fg), hasBga = o.col("backgroundActive", bga), hasFga = o.col("foregroundActive", fga);
		ButtonOption opt = style == "simple" ? ButtonOption::Simple() : style == "ascii" ? ButtonOption::Ascii() : style == "border" ? ButtonOption::Border() : ButtonOption::Animated();
		if (style != "simple" && style != "ascii" && style != "border" && style != "animated")
			throw ValueError("Tui.button: unknown style '" + style + "', use \"simple\", \"ascii\", \"border\" or \"animated\"", a.line, a.col);
		if (style == "animated" && hasBg)
			opt = hasFg && hasBga && hasFga ? ButtonOption::Animated(bg, fg, bga, fga) : hasFg ? ButtonOption::Animated(bg, fg) : ButtonOption::Animated(bg);
		Value tf;
		if (o.fnc("transform", tf))
			opt.transform = entryTransform(tf);
		entryColors(o, opt.animated_colors, a);
		o.done("style, background, foreground, backgroundActive, foregroundActive, foregroundColors, backgroundColors, transform");
		opt.label = &h->st->label;
		opt.on_click = callback(a.v(1));
		return finish(h, Button(opt));
	});
	m.fn("checkbox", {{"label", "str"}, {"checked?", "bool"}, {"options?", "dict"}}, "Component", "A box the user ticks with Space, Return or the mouse. options: \"onChange\" (a function called after a change), \"transform\".", [](Args &a) {
		Opts o(a, 2, "Tui.checkbox");
		HolderP h = holder("checkbox");
		h->st->label = a.s(0);
		h->st->flag = a.has(1) && a.b(1);
		CheckboxOption opt = CheckboxOption::Simple();
		Value f;
		if (o.fnc("onChange", f))
			opt.on_change = callback(f);
		if (o.fnc("transform", f))
			opt.transform = entryTransform(f);
		o.done("onChange, transform");
		opt.label = &h->st->label;
		opt.checked = &h->st->flag;
		return finish(h, Checkbox(opt));
	});
	m.fn("input", {{"text?", "str"}, {"placeholder?", "str"}, {"options?", "dict"}}, "Component", "A field the user types into. options: \"password\" (show stars), \"multiline\" (default true; false makes Return call onEnter only), \"insert\" (default true; false overtypes), \"onChange\", \"onEnter\" (functions), \"style\" (\"default\" or \"spacious\"), \"transform\" (a function that draws the field from {\"element\", \"hovered\", \"focused\", \"isPlaceholder\"}).", [](Args &a) {
		Opts o(a, 2, "Tui.input");
		HolderP h = holder("input");
		State *st = h->st.get();
		st->text = a.has(0) ? a.s(0) : "";
		st->placeholder = a.has(1) ? a.s(1) : "";
		st->cursor = (int)st->text.size();
		std::string style = "default";
		o.str("style", style);
		if (style != "default" && style != "spacious")
			throw ValueError("Tui.input: unknown style '" + style + "', use \"default\" or \"spacious\"", a.line, a.col);
		InputOption opt = style == "spacious" ? InputOption::Spacious() : InputOption::Default();
		o.flag("password", st->password);
		o.flag("multiline", st->multiline);
		o.flag("insert", st->insert);
		Value f;
		if (o.fnc("onChange", f))
			opt.on_change = callback(f);
		if (o.fnc("onEnter", f))
			opt.on_enter = callback(f);
		if (o.fnc("transform", f)) {
			Value tf = f;
			opt.transform = [tf](InputState s) -> Element {
				Value r = safeCall(tf, {dictOf({{"element", wrapElement(s.element)}, {"hovered", Value::Bool(s.hovered)}, {"focused", Value::Bool(s.focused)}, {"isPlaceholder", Value::Bool(s.is_placeholder)}})});
				return isInstanceOf(r, "Element") || r.type == ValueType::STRING ? elementOf(r, "transform", 0, 0) : s.element;
			};
		}
		o.done("password, multiline, insert, onChange, onEnter, style, transform");
		opt.content = &st->text;
		opt.placeholder = &st->placeholder;
		opt.password = &st->password;
		opt.multiline = &st->multiline;
		opt.insert = &st->insert;
		opt.cursor_position = &st->cursor;
		return finish(h, Input(opt));
	});
	auto listOptions = [](Opts &o, std::function<void()> &onChange, std::function<Element(const EntryState &)> &transform) {
		Value f;
		if (o.fnc("onChange", f))
			onChange = callback(f);
		if (o.fnc("transform", f))
			transform = entryTransform(f);
	};
	m.fn("menu", {{"entries", "list[str]"}, {"selected?", "int"}, {"options?", "dict"}}, "Component", "A list to pick one entry from with the arrow keys or the mouse. options: \"style\" (\"vertical\" default, \"horizontal\", \"verticalAnimated\", \"horizontalAnimated\", \"toggle\"), \"onChange\" (the selection moved), \"onEnter\" (Return was pressed), \"transform\" (draws one entry), \"direction\", \"prefix\", \"infix\", \"postfix\" (functions that return an Element put before the entries, between two entries, after them), \"foregroundColors\" and \"backgroundColors\" ([inactive, active], faded between), and the moving underline: \"underline\" (bool), \"underlineColor\", \"underlineColorInactive\", \"animationSeconds\", \"easing\", \"leaderEasing\", \"followerEasing\".", [listOptions](Args &a) {
		Opts o(a, 2, "Tui.menu");
		HolderP h = holder("menu");
		State *st = h->st.get();
		st->entries = stringsOf(a.v(0));
		st->selected = st->focused = a.has(1) ? (int)a.i(1) : 0;
		std::string style = "vertical", dir, easing;
		o.str("style", style);
		MenuOption opt = style == "vertical" ? MenuOption::Vertical() : style == "horizontal" ? MenuOption::Horizontal() : style == "verticalAnimated" ? MenuOption::VerticalAnimated() : style == "horizontalAnimated" ? MenuOption::HorizontalAnimated() : MenuOption::Toggle();
		if (style != "vertical" && style != "horizontal" && style != "verticalAnimated" && style != "horizontalAnimated" && style != "toggle")
			throw ValueError("Tui.menu: unknown style '" + style + "', use \"vertical\", \"horizontal\", \"verticalAnimated\", \"horizontalAnimated\" or \"toggle\"", a.line, a.col);
		listOptions(o, opt.on_change, opt.entries_option.transform);
		Value f;
		if (o.fnc("onEnter", f))
			opt.on_enter = callback(f);
		if (o.str("direction", dir))
			opt.direction = directionOf(dir, "Tui.menu", a.line, a.col);
		o.col("underlineColor", opt.underline.color_active);
		o.col("underlineColorInactive", opt.underline.color_inactive);
		double secs;
		if (o.num("animationSeconds", secs))
			opt.underline.SetAnimationDuration(animation::Duration((float)secs));
		if (o.str("easing", easing))
			opt.underline.SetAnimationFunction(easingOf(easing, "Tui.menu", a.line, a.col));
		std::string lead, follow;
		bool hasLead = o.str("leaderEasing", lead), hasFollow = o.str("followerEasing", follow);
		if (hasLead || hasFollow)
			opt.underline.SetAnimationFunction(easingOf(hasLead ? lead : "quadraticInOut", "Tui.menu", a.line, a.col), easingOf(hasFollow ? follow : "quadraticInOut", "Tui.menu", a.line, a.col));
		o.flag("underline", opt.underline.enabled);
		if (o.fnc("prefix", f))
			opt.elements_prefix = elementMaker(f);
		if (o.fnc("infix", f))
			opt.elements_infix = elementMaker(f);
		if (o.fnc("postfix", f))
			opt.elements_postfix = elementMaker(f);
		entryColors(o, opt.entries_option.animated_colors, a);
		o.done("style, onChange, onEnter, transform, direction, underline, underlineColor, underlineColorInactive, animationSeconds, easing, leaderEasing, followerEasing, prefix, infix, postfix, foregroundColors, backgroundColors");
		opt.entries = &st->entries;
		opt.selected = &st->selected;
		opt.focused_entry = &st->focused;
		return finish(h, Menu(opt));
	});
	m.fn("menuEntry", {{"label", "str"}, {"options?", "dict"}}, "Component", "One entry to put in a vertical or horizontal container, for a menu built by hand (with separators or other components between the entries). options: \"transform\", \"foregroundColors\" and \"backgroundColors\" ([inactive, active]).", [](Args &a) {
		Opts o(a, 1, "Tui.menuEntry");
		HolderP h = holder("menuEntry");
		h->st->label = a.s(0);
		MenuEntryOption opt;
		Value f;
		if (o.fnc("transform", f))
			opt.transform = entryTransform(f);
		entryColors(o, opt.animated_colors, a);
		o.done("transform, foregroundColors, backgroundColors");
		opt.label = &h->st->label;
		return finish(h, MenuEntry(opt));
	});
	m.fn("radiobox", {{"entries", "list[str]"}, {"selected?", "int"}, {"options?", "dict"}}, "Component", "A list of round boxes, one of them marked. options: \"onChange\", \"transform\".", [listOptions](Args &a) {
		Opts o(a, 2, "Tui.radiobox");
		HolderP h = holder("radiobox");
		State *st = h->st.get();
		st->entries = stringsOf(a.v(0));
		st->selected = st->focused = a.has(1) ? (int)a.i(1) : 0;
		RadioboxOption opt = RadioboxOption::Simple();
		listOptions(o, opt.on_change, opt.transform);
		o.done("onChange, transform");
		opt.entries = &st->entries;
		opt.selected = &st->selected;
		opt.focused_entry = &st->focused;
		return finish(h, Radiobox(opt));
	});
	m.fn("dropdown", {{"entries", "list[str]"}, {"selected?", "int"}, {"options?", "dict"}}, "Component", "A closed line showing the picked entry, which opens into a list. options: \"onChange\", \"open\" (start open), \"transform\" (a function that draws it from (open, title Element, list Element)).", [](Args &a) {
		Opts o(a, 2, "Tui.dropdown");
		HolderP h = holder("dropdown");
		State *st = h->st.get();
		st->entries = stringsOf(a.v(0));
		st->selected = st->focused = a.has(1) ? (int)a.i(1) : 0;
		DropdownOption opt;
		o.flag("open", st->flag);
		Value f;
		if (o.fnc("onChange", f))
			opt.radiobox.on_change = callback(f);
		if (o.fnc("transform", f)) {
			Value tf = f;
			opt.transform = [tf](bool open, Element title, Element list) -> Element {
				Element fallback = open ? vbox({title, list}) : title;
				Value r = safeCall(tf, {Value::Bool(open), wrapElement(title), wrapElement(list)});
				return isInstanceOf(r, "Element") || r.type == ValueType::STRING ? elementOf(r, "transform", 0, 0) : fallback;
			};
		}
		o.done("onChange, open, transform");
		opt.open = &st->flag;
		opt.checkbox.checked = &st->flag; // v7 takes the open state from here
		opt.radiobox.entries = &st->entries;
		opt.radiobox.selected = &st->selected;
		opt.radiobox.focused_entry = &st->focused;
		return finish(h, Dropdown(opt));
	});
	m.fn("toggle", {{"entries", "list[str]"}, {"selected?", "int"}}, "Component", "The entries on one line, one of them picked: a switch between a few choices.", [](Args &a) {
		HolderP h = holder("toggle");
		h->st->entries = stringsOf(a.v(0));
		h->st->selected = a.has(1) ? (int)a.i(1) : 0;
		return finish(h, Toggle(&h->st->entries, &h->st->selected));
	});
	m.fn("slider", {{"value", "num"}, {"min", "num"}, {"max", "num"}, {"step?", "num"}, {"options?", "dict"}}, "Component", "A bar the user moves with the arrow keys or the mouse. With int arguments the value is an int, else a float. step defaults to a 20th of the range. options: \"direction\" (default \"right\"), \"colorActive\", \"colorInactive\", \"onChange\".", [](Args &a) {
		Opts o(a, 4, "Tui.slider");
		HolderP h = holder("slider");
		State *st = h->st.get();
		st->isInt = a.v(0).type == ValueType::INT && a.v(1).type == ValueType::INT && a.v(2).type == ValueType::INT && (!a.has(3) || a.v(3).type == ValueType::INT);
		if (a.f(1) >= a.f(2))
			throw ValueError("Tui.slider: min must be less than max", a.line, a.col);
		if (a.has(3) && a.f(3) <= 0)
			throw ValueError("Tui.slider: step must be greater than 0", a.line, a.col);
		std::string dir = "right";
		o.str("direction", dir);
		Color active = Color::White, inactive = Color::GrayDark;
		o.col("colorActive", active);
		o.col("colorInactive", inactive);
		Value f;
		std::function<void()> onChange;
		if (o.fnc("onChange", f))
			onChange = callback(f);
		o.done("direction, colorActive, colorInactive, onChange");
		Direction d = directionOf(dir, "Tui.slider", a.line, a.col);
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
	m.fn("resizableSplit", {{"main", "Component"}, {"back", "Component"}, {"side", "str"}, {"size?", "int"}, {"options?", "dict"}}, "Component", "Two components with a divider the user drags with the mouse. main sits on side (\"left\", \"right\", \"up\", \"down\") and is size cells big (default 20 across, 10 down). options: \"min\", \"max\" (limits of size), \"separator\" (a function that returns the divider Element).", [](Args &a) {
		Opts o(a, 4, "Tui.resizableSplit");
		HolderP h = holder("resizableSplit");
		State *st = h->st.get();
		Direction d = directionOf(a.s(2), "Tui.resizableSplit", a.line, a.col);
		st->size = a.has(3) ? (int)a.i(3) : (d == Direction::Left || d == Direction::Right ? 20 : 10);
		ResizableSplitOption opt;
		opt.main = componentOf(a.v(0), "Tui.resizableSplit", a.line, a.col);
		opt.back = componentOf(a.v(1), "Tui.resizableSplit", a.line, a.col);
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
	m.fn("collapsible", {{"label", "str"}, {"child", "Component"}, {"open?", "bool"}}, "Component", "A line with the label that shows or hides the child when the user activates it.", [](Args &a) {
		HolderP h = holder("collapsible");
		h->st->label = a.s(0);
		h->st->flag = a.has(2) && a.b(2);
		return finish(h, Collapsible(&h->st->label, componentOf(a.v(1), "Tui.collapsible", a.line, a.col), &h->st->flag));
	});
	m.fn("maybe", {{"child", "Component"}, {"shown", "bool | function"}}, "Component", "The child, shown and active only while shown is true. shown is a bool (change it with setShown) or a function called at every draw.", [](Args &a) {
		HolderP h = holder("maybe");
		Component child = componentOf(a.v(0), "Tui.maybe", a.line, a.col);
		if (a.v(1).type == ValueType::BOOL) {
			h->st->flag = a.b(1);
			return finish(h, Maybe(child, &h->st->flag));
		}
		Value f = a.v(1);
		return finish(h, Maybe(child, [f] {
			Value r = safeCall(f, {});
			return r.type == ValueType::BOOL && r.asBool();
		}));
	});
	m.fn("modal", {{"main", "Component"}, {"dialog", "Component"}, {"shown?", "bool"}}, "Component", "main, with dialog drawn centered over it and taking all events while shown is true (change it with setShown).", [](Args &a) {
		HolderP h = holder("modal");
		h->st->flag = a.has(2) && a.b(2);
		return finish(h, Modal(componentOf(a.v(0), "Tui.modal", a.line, a.col), componentOf(a.v(1), "Tui.modal", a.line, a.col), &h->st->flag));
	});
	m.fn("hoverable", {{"child", "Component"}, {"onChange?", "function"}}, "Component", "The child, with knowledge of the mouse being over it: read it with hovered(), or get onChange(bool) at every change.", [](Args &a) {
		HolderP h = holder("hoverable");
		Component child = componentOf(a.v(0), "Tui.hoverable", a.line, a.col);
		std::shared_ptr<State> st = h->st;
		Value f = a.has(1) ? a.v(1) : Value::None();
		bool has = a.has(1);
		return finish(h, Hoverable(child, [st, f, has](bool over) {
			st->hover = over;
			if (has)
				safeCall(f, {Value::Bool(over)});
		}));
	});
	m.fn("floatingWindow", {{"inner", "Component"}, {"options?", "dict"}}, "Component", "A window the user can drag and resize with the mouse; put several in Tui.stacked. options: \"title\", \"left\", \"top\", \"width\", \"height\" (cells), \"resizeLeft\", \"resizeRight\", \"resizeTop\", \"resizeDown\" (bools, default true), \"render\" (a function that draws it from {\"inner\", \"title\", \"active\", \"drag\", \"resize\", \"hoverLeft\", \"hoverRight\", \"hoverTop\", \"hoverDown\"}).", [](Args &a) {
		Opts o(a, 1, "Tui.floatingWindow");
		HolderP h = holder("floatingWindow");
		State *st = h->st.get();
		WindowOptions opt;
		opt.inner = componentOf(a.v(0), "Tui.floatingWindow", a.line, a.col);
		o.str("title", st->label);
		double n;
		if (o.num("left", n)) st->left = (int)n;
		if (o.num("top", n)) st->top = (int)n;
		if (o.num("width", n)) st->width = (int)n;
		if (o.num("height", n)) st->height = (int)n;
		bool b;
		if (o.flag("resizeLeft", b)) opt.resize_left = b;
		if (o.flag("resizeRight", b)) opt.resize_right = b;
		if (o.flag("resizeTop", b)) opt.resize_top = b;
		if (o.flag("resizeDown", b)) opt.resize_down = b;
		Value f;
		if (o.fnc("render", f)) {
			Value rf = f;
			opt.render = [rf](const WindowRenderState &s) -> Element {
				Value r = safeCall(rf, {dictOf({{"inner", wrapElement(s.inner)}, {"title", Value::String(s.title)}, {"active", Value::Bool(s.active)}, {"drag", Value::Bool(s.drag)}, {"resize", Value::Bool(s.resize)}, {"hoverLeft", Value::Bool(s.hover_left)}, {"hoverRight", Value::Bool(s.hover_right)}, {"hoverTop", Value::Bool(s.hover_top)}, {"hoverDown", Value::Bool(s.hover_down)}})});
				return isInstanceOf(r, "Element") || r.type == ValueType::STRING ? elementOf(r, "render", 0, 0) : window(text(s.title), s.inner);
			};
		}
		o.done("title, left, top, width, height, resizeLeft, resizeRight, resizeTop, resizeDown, render");
		opt.title = &st->label;
		opt.left = &st->left;
		opt.top = &st->top;
		opt.width = &st->width;
		opt.height = &st->height;
		return finish(h, Window(opt));
	});
	m.fn("renderer", {{"draw", "function"}, {"child?", "Component"}}, "Component", "A component drawn by a y-- function. With a child: draw() returns the Element (usually built around child.render()), and the child gets the events. Without: draw(focused) returns the Element, and the component can take the focus.", [](Args &a) {
		Value f = a.v(0);
		if (a.has(1))
			return wrapComponent(Renderer(componentOf(a.v(1), "Tui.renderer", a.line, a.col), [f]() -> Element {
				Value r = safeCall(f, {});
				return isInstanceOf(r, "Element") || r.type == ValueType::STRING ? elementOf(r, "draw", 0, 0) : text("");
			}));
		return wrapComponent(Renderer([f](bool focused) -> Element {
			Value r = safeCall(f, {Value::Bool(focused)});
			return isInstanceOf(r, "Element") || r.type == ValueType::STRING ? elementOf(r, "draw", 0, 0) : text("");
		}));
	});
	m.fn("catchEvent", {{"child", "Component"}, {"handler", "function"}}, "Component", "The child, with handler(event) asked first about every event: true means the event is used up, false passes it on to the child.", [](Args &a) {
		Value f = a.v(1);
		return wrapComponent(CatchEvent(componentOf(a.v(0), "Tui.catchEvent", a.line, a.col), [f](Event e) {
			Value r = safeCall(f, {wrapEvent(e)});
			return r.type == ValueType::BOOL && r.asBool();
		}));
	});
	m.fn("custom", {{"parts", "dict"}}, "Component", "A component whose behaviour is written in y--. parts: \"render\" (a function (focused) that returns the Element), \"event\" (a function (event) that returns true when it used the event), \"animation\" (a function (seconds) called while an animation runs), \"focusable\" (default true), \"children\" (a list of components that get the events the event function leaves).", [](Args &a) {
		Opts o(a, 0, "Tui.custom");
		auto cst = std::make_shared<Custom>();
		cst->hasRender = o.fnc("render", cst->render);
		cst->hasEvent = o.fnc("event", cst->event);
		cst->hasAnim = o.fnc("animation", cst->anim);
		o.flag("focusable", cst->focusable);
		Value kids;
		if (o.take("children", kids)) {
			if (kids.type != ValueType::LIST)
				throw TypeError("Tui.custom: \"children\" must be a list of components", a.line, a.col);
			for (const auto &k : componentsOf(kids, "Tui.custom", a.line, a.col))
				cst->Add(k);
		}
		o.done("render, event, animation, focusable, children");
		return wrapComponent(cst);
	});

	// ---- every component
	C.method("kind", {}, "str", "The function that made the component (\"input\", \"menu\", ...), or \"\" for one that keeps no value.", [self](Args &a) {
		auto *h = dynamic_cast<Holder *>(self(a).get());
		return Value::String(h ? h->st->kind : "");
	});
	C.method("render", {}, "Element", "What the component looks like now.", [self](Args &a) {
		Element e = self(a)->Render();
		raisePending();
		return wrapElement(e);
	});
	C.method("onEvent", {{"event", "Event | str"}}, "bool", "Give the component an event (an Event, or a key name), as if the user had made it. True when the component used it.", [self](Args &a) {
		bool used = self(a)->OnEvent(eventOf(a.v(0), "Tui.Component.onEvent", a.line, a.col));
		raisePending();
		return Value::Bool(used);
	});
	C.method("styled", {{"style", "function | str"}}, "Component", "The same component, drawn through a style: a function from Element to Element, or the name of a style method without arguments.", [self](Args &a) {
		return wrapComponent(self(a) | ElementDecorator(decoratorOf(a.v(0), "Tui.Component.styled", a.line, a.col)));
	});
	C.method("add", {{"child", "Component"}}, "None", "Add a child at the end.", [self](Args &a) {
		self(a)->Add(componentOf(a.v(0), "Tui.Component.add", a.line, a.col));
		return Value::None();
	});
	C.method("detach", {}, "None", "Take the component out of its parent.", [self](Args &a) {
		self(a)->Detach();
		return Value::None();
	});
	C.method("detachAllChildren", {}, "None", "Remove every child.", [self](Args &a) {
		self(a)->DetachAllChildren();
		return Value::None();
	});
	C.method("childCount", {}, "int", "Number of children.", [self](Args &a) { return Value::Int((long long)self(a)->ChildCount()); });
	C.method("childAt", {{"index", "int"}}, "Component", "One child.", [self](Args &a) {
		Component c = self(a);
		if (a.i(0) < 0 || (size_t)a.i(0) >= c->ChildCount())
			throw IndexError("Tui.Component.childAt: index " + std::to_string(a.i(0)) + " out of range (" + std::to_string(c->ChildCount()) + " children)", a.line, a.col);
		return wrapComponent(c->ChildAt((size_t)a.i(0)));
	});
	C.method("index", {}, "int", "The component's position among its parent's children, or -1 without a parent.", [self](Args &a) { return Value::Int(self(a)->Parent() ? self(a)->Index() : -1); });
	C.method("isActive", {}, "bool", "True when the component is the one its parent passes events to.", [self](Args &a) { return Value::Bool(self(a)->Active()); });
	C.method("isFocused", {}, "bool", "True when the component has the keyboard focus (it and all its ancestors are active).", [self](Args &a) { return Value::Bool(self(a)->Focused()); });
	C.method("isFocusable", {}, "bool", "True when the component can take the focus.", [self](Args &a) { return Value::Bool(self(a)->Focusable()); });
	C.method("takeFocus", {}, "None", "Give the keyboard focus to this component.", [self](Args &a) {
		self(a)->TakeFocus();
		return Value::None();
	});
	C.method("setActiveChild", {{"child", "Component"}}, "None", "Make a child the one that gets the events.", [self](Args &a) {
		self(a)->SetActiveChild(componentOf(a.v(0), "Tui.Component.setActiveChild", a.line, a.col));
		return Value::None();
	});
	C.method("activeChild", {}, "Component", "The child that gets the events, or None.", [self](Args &a) {
		Component c = self(a)->ActiveChild();
		return c ? wrapComponent(c) : Value::None();
	});
	C.method("animate", {{"seconds", "float"}}, "None", "Advance the component's animations by a time, as the application does between frames.", [self](Args &a) {
		animation::Params p{animation::Duration((float)a.f(0))};
		self(a)->OnAnimation(p);
		raisePending();
		return Value::None();
	});

	// ---- the value of a component, by kind
	C.method("text", {}, "str", "What an input holds.", [](Args &a) { return Value::String(stateOf(a, "text", {"input"})->text); });
	C.method("setText", {{"text", "str"}}, "None", "Replace what an input holds; the cursor goes to the end.", [](Args &a) {
		State *st = stateOf(a, "setText", {"input"});
		st->text = a.s(0);
		st->cursor = (int)st->text.size();
		return Value::None();
	});
	C.method("cursor", {}, "int", "The cursor of an input, as a byte position in its text.", [](Args &a) { return Value::Int(stateOf(a, "cursor", {"input"})->cursor); });
	C.method("setCursor", {{"position", "int"}}, "None", "Move the cursor of an input.", [](Args &a) {
		State *st = stateOf(a, "setCursor", {"input"});
		if (a.i(0) < 0 || a.i(0) > (long long)st->text.size())
			throw ValueError("Tui.Component.setCursor: position must be from 0 to " + std::to_string(st->text.size()), a.line, a.col);
		st->cursor = (int)a.i(0);
		return Value::None();
	});
	C.method("setPlaceholder", {{"text", "str"}}, "None", "The faint text an empty input shows.", [](Args &a) {
		stateOf(a, "setPlaceholder", {"input"})->placeholder = a.s(0);
		return Value::None();
	});
	C.method("setPassword", {{"on", "bool"}}, "None", "Show the text of an input as stars, or as it is.", [](Args &a) {
		stateOf(a, "setPassword", {"input"})->password = a.b(0);
		return Value::None();
	});
	C.method("checked", {}, "bool", "Whether a checkbox is ticked.", [](Args &a) { return Value::Bool(stateOf(a, "checked", {"checkbox"})->flag); });
	C.method("setChecked", {{"on", "bool"}}, "None", "Tick or clear a checkbox.", [](Args &a) {
		stateOf(a, "setChecked", {"checkbox"})->flag = a.b(0);
		return Value::None();
	});
	C.method("label", {}, "str", "The label of a button, checkbox, menuEntry or collapsible; the title of a floatingWindow.", [](Args &a) { return Value::String(stateOf(a, "label", {"button", "checkbox", "menuEntry", "collapsible", "floatingWindow"})->label); });
	C.method("setLabel", {{"text", "str"}}, "None", "Change the label (see label).", [](Args &a) {
		stateOf(a, "setLabel", {"button", "checkbox", "menuEntry", "collapsible", "floatingWindow"})->label = a.s(0);
		return Value::None();
	});
	C.method("selected", {}, "int", "The index of the picked entry (menu, radiobox, dropdown, toggle) or of the active child (vertical, horizontal, tab).", [](Args &a) { return Value::Int(stateOf(a, "selected", {"menu", "radiobox", "dropdown", "toggle", "vertical", "horizontal", "tab"})->selected); });
	C.method("setSelected", {{"index", "int"}}, "None", "Pick an entry, or make a child active (see selected).", [](Args &a) {
		State *st = stateOf(a, "setSelected", {"menu", "radiobox", "dropdown", "toggle", "vertical", "horizontal", "tab"});
		long long n = st->entries.empty() ? (long long)(*a.handle<Component>())->ChildAt(0)->ChildCount() : (long long)st->entries.size();
		if (a.i(0) < 0 || a.i(0) >= std::max(n, 1LL))
			throw IndexError("Tui.Component.setSelected: index " + std::to_string(a.i(0)) + " out of range (" + std::to_string(n) + " choices)", a.line, a.col);
		st->selected = st->focused = (int)a.i(0);
		return Value::None();
	});
	C.method("entries", {}, "list[str]", "The entries of a menu, radiobox, dropdown or toggle.", [](Args &a) {
		std::vector<Value> out;
		for (const auto &e : stateOf(a, "entries", {"menu", "radiobox", "dropdown", "toggle"})->entries)
			out.push_back(Value::String(e));
		return Value::List(out);
	});
	C.method("setEntries", {{"entries", "list[str]"}}, "None", "Replace the entries; the selection is kept when it still fits, else it goes to the last entry.", [](Args &a) {
		State *st = stateOf(a, "setEntries", {"menu", "radiobox", "dropdown", "toggle"});
		st->entries = stringsOf(a.v(0));
		int last = std::max(0, (int)st->entries.size() - 1);
		st->selected = std::min(st->selected, last);
		st->focused = std::min(st->focused, last);
		return Value::None();
	});
	C.method("value", {}, "num", "The value of a slider.", [](Args &a) {
		State *st = stateOf(a, "value", {"slider"});
		return st->isInt ? Value::Int(st->ival) : Value::Float(st->fval);
	});
	C.method("setValue", {{"value", "num"}}, "None", "Set the value of a slider.", [](Args &a) {
		State *st = stateOf(a, "setValue", {"slider"});
		st->ival = (int)a.f(0);
		st->fval = (float)a.f(0);
		return Value::None();
	});
	C.method("shown", {}, "bool", "Whether the child of a maybe (made with a bool) or the dialog of a modal is shown; whether a collapsible or a dropdown is open.", [](Args &a) { return Value::Bool(stateOf(a, "shown", {"maybe", "modal", "collapsible", "dropdown"})->flag); });
	C.method("setShown", {{"on", "bool"}}, "None", "Show or hide (see shown).", [](Args &a) {
		stateOf(a, "setShown", {"maybe", "modal", "collapsible", "dropdown"})->flag = a.b(0);
		return Value::None();
	});
	C.method("hovered", {}, "bool", "Whether the mouse is over a hoverable.", [](Args &a) { return Value::Bool(stateOf(a, "hovered", {"hoverable"})->hover); });
	C.method("splitSize", {}, "int", "The size of the main part of a resizableSplit, in cells.", [](Args &a) { return Value::Int(stateOf(a, "splitSize", {"resizableSplit"})->size); });
	C.method("setSplitSize", {{"cells", "int"}}, "None", "Move the divider of a resizableSplit.", [](Args &a) {
		if (a.i(0) < 0)
			throw ValueError("Tui.Component.setSplitSize: cells must not be negative", a.line, a.col);
		stateOf(a, "setSplitSize", {"resizableSplit"})->size = (int)a.i(0);
		return Value::None();
	});
	C.method("geometry", {}, "dict", "The {\"left\", \"top\", \"width\", \"height\"} of a floatingWindow.", [](Args &a) {
		State *st = stateOf(a, "geometry", {"floatingWindow"});
		return dictOf({{"left", Value::Int(st->left)}, {"top", Value::Int(st->top)}, {"width", Value::Int(st->width)}, {"height", Value::Int(st->height)}});
	});
	C.method("setGeometry", {{"left", "int"}, {"top", "int"}, {"width", "int"}, {"height", "int"}}, "None", "Move and resize a floatingWindow.", [](Args &a) {
		State *st = stateOf(a, "setGeometry", {"floatingWindow"});
		if (a.i(2) < 1 || a.i(3) < 1)
			throw ValueError("Tui.Component.setGeometry: width and height must be at least 1", a.line, a.col);
		st->left = (int)a.i(0);
		st->top = (int)a.i(1);
		st->width = (int)a.i(2);
		st->height = (int)a.i(3);
		return Value::None();
	});

	// ---- animation helpers
	m.fn("easings", {}, "list[str]", "The names of the easing curves, for Tui.ease, Tui.Animator and the animated menu.", [](Args &) {
		std::vector<Value> out;
		for (const auto &e : easings())
			out.push_back(Value::String(e.first));
		return Value::List(out);
	});
	m.fn("ease", {{"name", "str"}, {"t", "float"}}, "float", "An easing curve at t (0 to 1): how far along a movement is after that share of its time.", [](Args &a) { return Value::Float(easingOf(a.s(0), "Tui.ease", a.line, a.col)((float)a.f(1))); });
	Class &A = m.cls("Animator", "A number that moves from one value to another over a time, along an easing curve. Call advance with the time that passed (from the \"animation\" function of a custom component).");
	A.resource([](void *p) { delete static_cast<Anim *>(p); });
	A.ctor({{"from", "float"}, {"to", "float"}, {"seconds", "float"}, {"easing?", "str"}, {"delaySeconds?", "float"}}, "A value that goes from `from` to `to` in `seconds` (easing default \"linear\"), after an optional delay.", [](Args &a) -> void * {
		if (a.f(2) <= 0)
			throw ValueError("Tui.Animator: seconds must be greater than 0", a.line, a.col);
		auto *an = new Anim;
		std::unique_ptr<Anim> hold(an);
		an->value.reset(new float((float)a.f(0)));
		auto ease = a.has(3) ? easingOf(a.s(3), "Tui.Animator", a.line, a.col) : animation::easing::Function(animation::easing::Linear);
		an->animator.reset(new animation::Animator(an->value.get(), (float)a.f(1), animation::Duration((float)a.f(2)), ease, animation::Duration(a.has(4) ? (float)a.f(4) : 0.f)));
		return hold.release();
	});
	A.method("advance", {{"seconds", "float"}}, "float", "Let that much time pass; returns the value now.", [](Args &a) {
		auto *an = a.handle<Anim>();
		animation::Params p{animation::Duration((float)a.f(0))};
		an->animator->OnAnimation(p);
		return Value::Float(*an->value);
	});
	A.method("value", {}, "float", "The value now.", [](Args &a) { return Value::Float(*a.handle<Anim>()->value); });
	A.method("target", {}, "float", "The value it is moving to.", [](Args &a) { return Value::Float(a.handle<Anim>()->animator->to()); });
}
