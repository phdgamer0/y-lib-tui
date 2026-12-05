// The application: puts a component on the terminal, reads keyboard and mouse, redraws, until exit().
// Everything (drawing, events, posted functions) runs on the program's thread, inside loop() or runOnce().
#include "tui.hpp"
#include <ftxui/component/app.hpp>
#include <ftxui/component/loop.hpp>
using namespace ymmlib;
using namespace ftxui;

struct AppState {
	std::unique_ptr<App> app;
	std::unique_ptr<Loop> loop; // for runOnce: one Loop per component until it quits
	Component looping;
	Value onSelection;
	bool hasOnSelection = false;
};

void registerApp(Module &m) {
	Class &A = m.cls("App", "Runs a component on the terminal. While loop() runs, the component's functions run on the program's thread; a y-- error in one of them ends the loop and is raised by loop().");
	A.resource([](void *p) {
		auto *s = static_cast<AppState *>(p);
		if (s->app && App::Active() == s->app.get())
			s->app->Exit();
		delete s;
	});
	A.ctor({{"mode", "str"}, {"width?", "int"}, {"height?", "int"}}, "mode is \"fullscreen\" (the whole terminal, on the alternate screen), \"fullscreenPrimary\" (the whole terminal, drawn on the normal screen), \"fitComponent\" (as much room as the component asks, below the prompt), \"terminalOutput\" (the terminal's width, as high as the component) or \"fixed\" (width x height cells).", [](Args &a) -> void * {
		std::string mode = a.s(0);
		auto *s = new AppState;
		std::unique_ptr<AppState> hold(s);
		if (mode == "fullscreen") s->app.reset(new App(App::FullscreenAlternateScreen()));
		else if (mode == "fullscreenPrimary") s->app.reset(new App(App::FullscreenPrimaryScreen()));
		else if (mode == "fitComponent") s->app.reset(new App(App::FitComponent()));
		else if (mode == "terminalOutput") s->app.reset(new App(App::TerminalOutput()));
		else if (mode == "fixed") {
			if (!a.has(1) || !a.has(2) || a.i(1) < 1 || a.i(2) < 1)
				throw ValueError("Tui.App: mode \"fixed\" needs a width and a height of at least 1", a.line, a.col);
			s->app.reset(new App(App::FixedSize((int)a.i(1), (int)a.i(2))));
		} else
			throw ValueError("Tui.App: unknown mode '" + mode + "', use \"fullscreen\", \"fullscreenPrimary\", \"fitComponent\", \"terminalOutput\" or \"fixed\"", a.line, a.col);
		return hold.release();
	});
	auto app = [](Args &a) { return a.handle<AppState>()->app.get(); };
	A.method("loop", {{"component", "Component"}}, "None", "Show the component and handle the user's input until exit() is called (from a component's function or a posted one). Blocks.", [](Args &a) {
		auto *s = a.handle<AppState>();
		if (App::Active())
			throw ValueError("Tui.App.loop: an App is already running", a.line, a.col);
		Component c = *a.handle<Component>(0, *componentClass);
		s->app->Loop(c);
		raisePending();
		return Value::None();
	});
	A.method("runOnce", {{"component", "Component"}}, "bool", "Handle what is waiting (input, posted functions), redraw if needed, and return at once: for a program with its own main loop. False once exit() was called; the next call starts again.", [](Args &a) {
		auto *s = a.handle<AppState>();
		Component c = *a.handle<Component>(0, *componentClass);
		if (!s->loop || s->looping != c) {
			s->loop.reset();
			s->loop.reset(new Loop(s->app.get(), c));
			s->looping = c;
		}
		s->loop->RunOnce();
		bool quit = s->loop->HasQuitted();
		if (quit) {
			s->loop.reset();
			s->looping.reset();
		}
		raisePending();
		return Value::Bool(!quit);
	});
	A.method("runOnceBlocking", {{"component", "Component"}}, "bool", "Like runOnce, but wait until there is something to handle.", [](Args &a) {
		auto *s = a.handle<AppState>();
		Component c = *a.handle<Component>(0, *componentClass);
		if (!s->loop || s->looping != c) {
			s->loop.reset();
			s->loop.reset(new Loop(s->app.get(), c));
			s->looping = c;
		}
		s->loop->RunOnceBlocking();
		bool quit = s->loop->HasQuitted();
		if (quit) {
			s->loop.reset();
			s->looping.reset();
		}
		raisePending();
		return Value::Bool(!quit);
	});
	A.method("exit", {}, "None", "End loop() (or make runOnce return false) after the current event.", [app](Args &a) {
		app(a)->Exit();
		return Value::None();
	});
	A.method("post", {{"task", "function"}}, "None", "Run task() on the program's thread inside the loop, after the current event; then redraw.", [app](Args &a) {
		Value f = a.v(0);
		app(a)->Post([f] { safeCall(f, {}); });
		return Value::None();
	});
	A.method("postEvent", {{"event", "Event | str"}}, "None", "Send an event (an Event or a key name) to the component as if the user had made it.", [app](Args &a) {
		app(a)->PostEvent(eventOf(a.v(0), "Tui.App.postEvent", a.line, a.col));
		return Value::None();
	});
	A.method("requestAnimationFrame", {}, "None", "Draw again soon, and give the components' animation functions the time that passed: call it from an animation function to keep animating.", [app](Args &a) {
		app(a)->RequestAnimationFrame();
		return Value::None();
	});
	A.method("trackMouse", {{"on", "bool"}}, "None", "Read the mouse (default on). Call before loop.", [app](Args &a) {
		app(a)->TrackMouse(a.b(0));
		return Value::None();
	});
	A.method("handlePipedInput", {{"on", "bool"}}, "None", "When the program's input is a pipe, read the keyboard from the terminal instead (default on). Call before loop.", [app](Args &a) {
		app(a)->HandlePipedInput(a.b(0));
		return Value::None();
	});
	A.method("forceHandleCtrlC", {{"on", "bool"}}, "None", "true: Ctrl+C ends the loop even when a component uses the key. false: Ctrl+C is an ordinary event only.", [app](Args &a) {
		app(a)->ForceHandleCtrlC(a.b(0));
		return Value::None();
	});
	A.method("forceHandleCtrlZ", {{"on", "bool"}}, "None", "true: Ctrl+Z suspends the program even when a component uses the key.", [app](Args &a) {
		app(a)->ForceHandleCtrlZ(a.b(0));
		return Value::None();
	});
	A.method("withRestoredIO", {{"task", "function"}}, "None", "Leave the interface, give the terminal back for task() (to run a shell or an editor, or to print), then return to the interface.", [app](Args &a) {
		Value f = a.v(0);
		app(a)->WithRestoredIO([f] { safeCall(f, {}); })();
		raisePending();
		return Value::None();
	});
	A.method("selection", {}, "str", "The text the user selected with the mouse.", [app](Args &a) { return Value::String(app(a)->GetSelection()); });
	A.method("onSelectionChange", {{"handler", "function"}}, "None", "Call handler() whenever the selected text changes.", [app](Args &a) {
		Value f = a.v(0);
		app(a)->SelectionChange([f] { safeCall(f, {}); });
		return Value::None();
	});
	A.method("terminalInfo", {}, "dict", "What the terminal said about itself once the loop started: {\"name\", \"version\", \"emulator\", \"emulatorVersion\", \"capabilities\" (list of str)}.", [app](Args &a) {
		App *p = app(a);
		std::vector<Value> caps;
		for (const auto &c : p->TerminalCapabilityNames())
			caps.push_back(Value::String(c));
		return dictOf({{"name", Value::String(p->TerminalName())}, {"version", Value::Int(p->TerminalVersion())}, {"emulator", Value::String(p->TerminalEmulatorName())}, {"emulatorVersion", Value::String(p->TerminalEmulatorVersion())}, {"capabilities", Value::List(caps)}});
	});
	A.method("isRunning", {}, "bool", "True while this App's loop runs.", [app](Args &a) { return Value::Bool(App::Active() == app(a)); });
	m.fn("requestAnimationFrame", {}, "None", "Ask the running App to draw again soon (for animations).", [](Args &) {
		animation::RequestAnimationFrame();
		return Value::None();
	});
	m.fn("exitApp", {}, "None", "End the loop of the App that is running now, if there is one.", [](Args &) {
		if (App *p = App::Active())
			p->Exit();
		return Value::None();
	});
}
