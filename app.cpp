// The application: puts a component on the terminal, reads keyboard and mouse, redraws, until exit().
// Everything (drawing, events, posted functions) runs on the program's thread, inside loop() or run_once().
#include "tui.hpp"
#include "enums.hpp"
#include <ftxui/component/app.hpp>
#include <ftxui/component/loop.hpp>
using namespace ymmlib;
using namespace ftxui;

struct AppState {
	std::unique_ptr<App> app;
	std::unique_ptr<Loop> loop; // for run_once: one Loop per component until it quits
	Component looping;
};

void registerApp(Module &m) {
	Class &A = m.cls("App", "Runs a component on the terminal. While loop() runs, the component's functions run on the program's thread; a y-- error in one of them ends the loop and is raised by loop(). The terminal is set up when the loop starts and given back when it ends or the App is freed.");
	A.resource([](void *p) {
		auto *s = static_cast<AppState *>(p);
		if (s->app && App::Active() == s->app.get())
			s->app->Exit();
		delete s;
	});
	A.ctor({{"mode", "AppMode"}, {"width?", "int"}, {"height?", "int"}}, "mode is an AppMode: FULLSCREEN, FULLSCREEN_PRIMARY, FIT_COMPONENT, TERMINAL_OUTPUT, or FIXED (width x height cells, both needed).", [](Args &a) -> void * {
		long long mode = a.i(0);
		auto *s = new AppState;
		std::unique_ptr<AppState> hold(s);
		if (mode == 0) s->app.reset(new App(App::FullscreenAlternateScreen()));
		else if (mode == 1) s->app.reset(new App(App::FullscreenPrimaryScreen()));
		else if (mode == 2) s->app.reset(new App(App::FitComponent()));
		else if (mode == 3) s->app.reset(new App(App::TerminalOutput()));
		else {
			if (!a.has(1) || !a.has(2) || a.i(1) < 1 || a.i(2) < 1 || a.i(1) > 2000 || a.i(2) > 2000)
				throw ValueError("Tui.App: mode FIXED needs a width and a height, each from 1 to 2000", a.line, a.col);
			s->app.reset(new App(App::FixedSize((int)a.i(1), (int)a.i(2))));
		}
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
	auto once = [](Args &a, bool blocking) {
		auto *s = a.handle<AppState>();
		Component c = *a.handle<Component>(0, *componentClass);
		if (!s->loop || s->looping != c) {
			s->loop.reset();
			s->loop.reset(new Loop(s->app.get(), c));
			s->looping = c;
		}
		blocking ? s->loop->RunOnceBlocking() : s->loop->RunOnce();
		bool quit = s->loop->HasQuitted();
		if (quit) {
			s->loop.reset();
			s->looping.reset();
		}
		raisePending();
		return Value::Bool(!quit);
	};
	A.method("run_once", {{"component", "Component"}}, "bool", "Handle what is waiting (input, posted functions), redraw if needed, and return at once: for a program with its own main loop. False once exit() was called; the next call starts again.", [once](Args &a) { return once(a, false); });
	A.method("run_once_blocking", {{"component", "Component"}}, "bool", "Like run_once, but wait until there is something to handle.", [once](Args &a) { return once(a, true); });
	A.method("exit", {}, "None", "End loop() (or make run_once return false) after the current event.", [app](Args &a) {
		app(a)->Exit();
		return Value::None();
	});
	A.staticFn("exit_running", {}, "None", "End the loop of the App that is running now, if there is one.", [](Args &) {
		if (App *p = App::Active())
			p->Exit();
		return Value::None();
	});
	A.method("post", {{"task", "function"}}, "None", "Run task() on the program's thread inside the loop, after the current event; then redraw.", [app](Args &a) {
		Value f = a.v(0);
		app(a)->Post([f] { safeCall(f, {}); });
		return Value::None();
	});
	A.method("post_event", {{"event", "Event | Key | str"}}, "None", "Send an event (an Event, a Key member, or a character) to the component as if the user had made it.", [app](Args &a) {
		app(a)->PostEvent(eventOf(a.v(0), "Tui.App.post_event", a.line, a.col));
		return Value::None();
	});
	A.method("request_animation_frame", {}, "None", "Draw again soon, and give the components' animation functions the time that passed: call it from an animation function to keep animating.", [app](Args &a) {
		app(a)->RequestAnimationFrame();
		return Value::None();
	});
	A.method("track_mouse", {{"on", "bool"}}, "None", "Read the mouse (default on). Call before loop.", [app](Args &a) {
		app(a)->TrackMouse(a.b(0));
		return Value::None();
	});
	A.method("handle_piped_input", {{"on", "bool"}}, "None", "When the program's input is a pipe, read the keyboard from the terminal instead (default on). Call before loop.", [app](Args &a) {
		app(a)->HandlePipedInput(a.b(0));
		return Value::None();
	});
	A.method("force_handle_ctrl_c", {{"on", "bool"}}, "None", "true: Ctrl+C ends the loop even when a component uses the key. false: Ctrl+C is an ordinary event only.", [app](Args &a) {
		app(a)->ForceHandleCtrlC(a.b(0));
		return Value::None();
	});
	A.method("force_handle_ctrl_z", {{"on", "bool"}}, "None", "true: Ctrl+Z suspends the program even when a component uses the key.", [app](Args &a) {
		app(a)->ForceHandleCtrlZ(a.b(0));
		return Value::None();
	});
	A.method("with_restored_io", {{"task", "function"}}, "None", "Leave the interface, give the terminal back for task() (to run a shell or an editor, or to print), then return to the interface.", [app](Args &a) {
		Value f = a.v(0);
		if (App::Active() != app(a))
			throw ValueError("Tui.App.with_restored_io: only while this App's loop runs (call it from a component's function or a posted one)", a.line, a.col);
		app(a)->WithRestoredIO([f] { safeCall(f, {}); })();
		raisePending();
		return Value::None();
	});
	A.method("selection", {}, "str", "The text the user selected with the mouse.", [app](Args &a) { return Value::String(app(a)->GetSelection()); });
	A.method("on_selection_change", {{"handler", "function"}}, "None", "Call handler() whenever the selected text changes.", [app](Args &a) {
		Value f = a.v(0);
		app(a)->SelectionChange([f] { safeCall(f, {}); });
		return Value::None();
	});
	A.method("terminal_info", {}, "TerminalInfo", "What the terminal said about itself once the loop started.", [app](Args &a) {
		App *p = app(a);
		std::vector<Value> caps;
		for (const auto &c : p->TerminalCapabilityNames())
			caps.push_back(Value::String(c));
		return fieldsObject(terminalInfoClass, {{"name", Value::String(p->TerminalName())}, {"version", Value::Int(p->TerminalVersion())}, {"emulator", Value::String(p->TerminalEmulatorName())}, {"emulator_version", Value::String(p->TerminalEmulatorVersion())}, {"capabilities", Value::List(caps)}});
	});
	A.method("is_running", {}, "bool", "True while this App's loop runs.", [app](Args &a) { return Value::Bool(App::Active() == app(a)); });
}
