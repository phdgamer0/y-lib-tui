// The fixed sets of values: y-- enums, and their conversion to FTXUI's own.
#include "tui.hpp"
#include "enums.hpp"
#include <ftxui/component/animation.hpp>
#include <ftxui/component/mouse.hpp>
#include <ftxui/screen/color_info.hpp>
#include <ftxui/screen/terminal.hpp>
using namespace ymmlib;
using namespace ftxui;

BorderStyle borderStyleOf(long long v) { return (BorderStyle)v; }
Direction directionOf(long long v) { return (Direction)v; }

// ---- keys
const std::vector<KeyName> &keys() {
	static std::vector<KeyName> v;
	if (v.empty()) {
		v = {{"ARROW_LEFT", Event::ArrowLeft}, {"ARROW_RIGHT", Event::ArrowRight}, {"ARROW_UP", Event::ArrowUp}, {"ARROW_DOWN", Event::ArrowDown},
			  {"CTRL_ARROW_LEFT", Event::ArrowLeftCtrl}, {"CTRL_ARROW_RIGHT", Event::ArrowRightCtrl}, {"CTRL_ARROW_UP", Event::ArrowUpCtrl}, {"CTRL_ARROW_DOWN", Event::ArrowDownCtrl},
			  {"BACKSPACE", Event::Backspace}, {"DELETE", Event::Delete}, {"RETURN", Event::Return}, {"ESCAPE", Event::Escape}, {"TAB", Event::Tab}, {"TAB_REVERSE", Event::TabReverse},
			  {"INSERT", Event::Insert}, {"HOME", Event::Home}, {"END", Event::End}, {"PAGE_UP", Event::PageUp}, {"PAGE_DOWN", Event::PageDown},
			  {"F1", Event::F1}, {"F2", Event::F2}, {"F3", Event::F3}, {"F4", Event::F4}, {"F5", Event::F5}, {"F6", Event::F6}, {"F7", Event::F7}, {"F8", Event::F8}, {"F9", Event::F9}, {"F10", Event::F10}, {"F11", Event::F11}, {"F12", Event::F12},
			  {"CUSTOM", Event::Custom}};
#define LETTER(x) \
	v.push_back({"CTRL_" #x, Event::Ctrl##x}); \
	v.push_back({"ALT_" #x, Event::Alt##x}); \
	v.push_back({"CTRL_ALT_" #x, Event::CtrlAlt##x});
		LETTER(A) LETTER(B) LETTER(C) LETTER(D) LETTER(E) LETTER(F) LETTER(G) LETTER(H) LETTER(I) LETTER(J) LETTER(K) LETTER(L) LETTER(M)
		LETTER(N) LETTER(O) LETTER(P) LETTER(Q) LETTER(R) LETTER(S) LETTER(T) LETTER(U) LETTER(V) LETTER(W) LETTER(X) LETTER(Y) LETTER(Z)
#undef LETTER
	}
	return v;
}
// key id (1-based position in keys()) of an event, 0 when it is none of them
long long keyOf(const Event &e) {
	const auto &k = keys();
	for (size_t i = 0; i < k.size(); i++)
		if (k[i].event == e)
			return (long long)i + 1;
	return 0;
}

// ---- easing
const std::vector<std::pair<const char *, float (*)(float)>> &easings() {
	using namespace animation::easing;
	static const std::vector<std::pair<const char *, float (*)(float)>> e{
		{"LINEAR", Linear}, {"QUADRATIC_IN", QuadraticIn}, {"QUADRATIC_OUT", QuadraticOut}, {"QUADRATIC_IN_OUT", QuadraticInOut}, {"CUBIC_IN", CubicIn}, {"CUBIC_OUT", CubicOut}, {"CUBIC_IN_OUT", CubicInOut},
		{"QUARTIC_IN", QuarticIn}, {"QUARTIC_OUT", QuarticOut}, {"QUARTIC_IN_OUT", QuarticInOut}, {"QUINTIC_IN", QuinticIn}, {"QUINTIC_OUT", QuinticOut}, {"QUINTIC_IN_OUT", QuinticInOut},
		{"SINE_IN", SineIn}, {"SINE_OUT", SineOut}, {"SINE_IN_OUT", SineInOut}, {"CIRCULAR_IN", CircularIn}, {"CIRCULAR_OUT", CircularOut}, {"CIRCULAR_IN_OUT", CircularInOut},
		{"EXPONENTIAL_IN", ExponentialIn}, {"EXPONENTIAL_OUT", ExponentialOut}, {"EXPONENTIAL_IN_OUT", ExponentialInOut}, {"ELASTIC_IN", ElasticIn}, {"ELASTIC_OUT", ElasticOut}, {"ELASTIC_IN_OUT", ElasticInOut},
		{"BACK_IN", BackIn}, {"BACK_OUT", BackOut}, {"BACK_IN_OUT", BackInOut}, {"BOUNCE_IN", BounceIn}, {"BOUNCE_OUT", BounceOut}, {"BOUNCE_IN_OUT", BounceInOut}};
	return e;
}
animation::easing::Function easingOf(long long v) { return easings()[(size_t)v].second; }

// FRAME_RATE -> "FrameRate"-style names become FRAME_RATE; digits stay with their word
static std::string upperSnake(const std::string &s) {
	std::string o;
	for (size_t i = 0; i < s.size(); i++) {
		char ch = s[i];
		if (i && isupper((unsigned char)ch) && (islower((unsigned char)s[i - 1]) || isdigit((unsigned char)s[i - 1])))
			o += '_';
		o += (char)toupper((unsigned char)ch);
	}
	return o;
}

void registerEnums(Module &m) {
	using M = std::vector<std::pair<std::string, long long>>;
	m.enumeration("BorderStyle", "The line a border or separator is drawn with.", M{{"LIGHT", 0}, {"DASHED", 1}, {"HEAVY", 2}, {"DOUBLE", 3}, {"ROUNDED", 4}, {"EMPTY", 5}});
	m.enumeration("Direction", "Where something grows to or moves towards.", M{{"UP", 0}, {"DOWN", 1}, {"LEFT", 2}, {"RIGHT", 3}});
	m.enumeration("Align", "How a paragraph lines up its rows.", M{{"LEFT", 0}, {"RIGHT", 1}, {"CENTER", 2}, {"JUSTIFY", 3}});
	m.enumeration("Axis", "Across (WIDTH) or down (HEIGHT), for Element.size.", M{{"WIDTH", 0}, {"HEIGHT", 1}});
	m.enumeration("Constraint", "How Element.size limits a size: LESS_THAN is at most, GREATER_THAN at least.", M{{"LESS_THAN", 0}, {"EQUAL", 1}, {"GREATER_THAN", 2}});
	m.enumeration("FlexDirection", "The main axis of a Flexbox.", M{{"ROW", 0}, {"ROW_INVERSED", 1}, {"COLUMN", 2}, {"COLUMN_INVERSED", 3}});
	m.enumeration("FlexWrap", "Whether a Flexbox wraps its children onto more lines.", M{{"NO_WRAP", 0}, {"WRAP", 1}, {"WRAP_INVERSED", 2}});
	m.enumeration("Justify", "How a Flexbox places its children along the main axis.", M{{"START", 0}, {"END", 1}, {"CENTER", 2}, {"STRETCH", 3}, {"SPACE_BETWEEN", 4}, {"SPACE_AROUND", 5}, {"SPACE_EVENLY", 6}});
	m.enumeration("AlignItems", "How a Flexbox places its children across the main axis.", M{{"START", 0}, {"END", 1}, {"CENTER", 2}, {"STRETCH", 3}});
	m.enumeration("AlignContent", "How a Flexbox places its lines when it has spare room across.", M{{"START", 0}, {"END", 1}, {"CENTER", 2}, {"STRETCH", 3}, {"SPACE_BETWEEN", 4}, {"SPACE_AROUND", 5}, {"SPACE_EVENLY", 6}});
	m.enumeration("CursorShape", "The terminal cursor.", M{{"HIDDEN", 0}, {"BLOCK_BLINKING", 1}, {"BLOCK", 2}, {"UNDERLINE_BLINKING", 3}, {"UNDERLINE", 4}, {"BAR_BLINKING", 5}, {"BAR", 6}});
	m.enumeration("ColorSupport", "How many colors a terminal shows.", M{{"NONE", 0}, {"COLORS_16", 1}, {"COLORS_256", 2}, {"TRUE_COLOR", 3}});
	m.enumeration("ColorKind", "What a Color is: DEFAULT (the terminal's own), BASIC (one of its 16), PALETTE (one of 256), RGB (any red-green-blue).", M{{"DEFAULT", 0}, {"BASIC", 1}, {"PALETTE", 2}, {"RGB", 3}});
	m.enumeration("Quirk", "A setting of the terminal: BLOCK_CHARACTERS (it draws the half-block characters), CURSOR_HIDING (it can hide the cursor), COMPONENT_ASCII (components use plain ASCII).", M{{"BLOCK_CHARACTERS", 0}, {"CURSOR_HIDING", 1}, {"COMPONENT_ASCII", 2}});
	m.enumeration("AppMode", "How an App uses the terminal: FULLSCREEN (the whole terminal, on the alternate screen), FULLSCREEN_PRIMARY (the whole terminal, drawn on the normal screen), FIT_COMPONENT (as much room as the component asks, below the prompt), TERMINAL_OUTPUT (the terminal's width, as high as the component), FIXED (width x height cells).", M{{"FULLSCREEN", 0}, {"FULLSCREEN_PRIMARY", 1}, {"FIT_COMPONENT", 2}, {"TERMINAL_OUTPUT", 3}, {"FIXED", 4}});
	m.enumeration("ButtonStyle", "The look of a Button.", M{{"SIMPLE", 0}, {"ASCII", 1}, {"BORDER", 2}, {"ANIMATED", 3}});
	m.enumeration("InputStyle", "The look of an Input.", M{{"PLAIN", 0}, {"SPACIOUS", 1}});
	m.enumeration("MenuStyle", "The look of a Menu.", M{{"VERTICAL", 0}, {"HORIZONTAL", 1}, {"VERTICAL_ANIMATED", 2}, {"HORIZONTAL_ANIMATED", 3}, {"TOGGLE", 4}});
	m.enumeration("MouseButton", "A mouse button, or the wheel.", M{{"LEFT", 0}, {"MIDDLE", 1}, {"RIGHT", 2}, {"NONE", 3}, {"WHEEL_UP", 4}, {"WHEEL_DOWN", 5}, {"WHEEL_LEFT", 6}, {"WHEEL_RIGHT", 7}});
	m.enumeration("MouseMotion", "What the mouse did.", M{{"RELEASED", 0}, {"PRESSED", 1}, {"MOVED", 2}});
	m.enumeration("Modifier", "Keys held during a mouse event; combine them as separate arguments.", M{{"SHIFT", 1}, {"META", 2}, {"CONTROL", 4}});
	m.enumeration("EventKind", "What an Event is: KEY (a special key), CHARACTER (a typed character), MOUSE, or OTHER (answers of the terminal about itself).", M{{"KEY", 0}, {"CHARACTER", 1}, {"MOUSE", 2}, {"OTHER", 3}});

	M km{{"NONE", 0}};
	long long id = 1;
	for (const auto &k : keys())
		km.push_back({k.name, id++});
	m.enumeration("Key", "A special key (not a typed character), for Event and for driving a component without a terminal. NONE is for an Event that is not one of these.", km);

	M em;
	id = 0;
	for (const auto &e : easings())
		em.push_back({e.first, id++});
	m.enumeration("Easing", "A curve that says how far a movement is after a share of its time.", em);

	// the 256 palette colors, by the names FTXUI gives them; a repeated name gets _2, _3, ...
	M pm;
	std::unordered_map<std::string, int> seen;
	for (int i = 0; i < 256; i++) {
		std::string n = upperSnake(GetColorInfo(Color::Palette256(i)).name);
		if (n.empty())
			n = "COLOR" + std::to_string(i);
		int k = ++seen[n];
		pm.push_back({k == 1 ? n : n + "_" + std::to_string(k), i});
	}
	m.enumeration("Palette", "The 256 colors of the terminal palette (the first 16 follow the terminal's own theme). Where a color is asked, a member works, or Color.palette(member).", pm);
}
