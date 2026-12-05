// Table (a grid with borders and per-part styles) and Canvas (drawing with dots and blocks).
#include "tui.hpp"
using namespace ymmlib;
using namespace ftxui;

Class *canvasClass = nullptr;

struct Sel { // a part of a table; keeps the table alive
	std::shared_ptr<Table> table;
	TableSelection sel;
};
// the last argument of a canvas call: a color, or a cell style dict
static std::function<void(Cell &)> styleArg(Args &a, size_t i, const std::string &fn) {
	if (!a.has(i))
		return [](Cell &) {};
	if (a.v(i).type == ValueType::DICT)
		return stylizerOf(a.v(i), fn, a.line, a.col);
	Color col = colorOf(a.v(i), fn, a.line, a.col);
	return [col](Cell &cell) { cell.foreground_color = col; };
}

void registerTable(Module &m) {
	Class &T = m.cls("Table", "A grid of cells with borders, separators and styles for rows, columns and single cells. Select a part, style it, then render().");
	T.resource([](void *p) { delete static_cast<std::shared_ptr<Table> *>(p); });
	T.ctor({{"rows", "list[list]"}}, "A table from a list of rows; a cell is a str or an Element.", [](Args &a) -> void * {
		std::vector<std::vector<Element>> rows;
		for (const auto &r : static_cast<ListObject *>(a.v(0).ref.get())->elements)
			rows.push_back(elementsOf(r, "Tui.Table", a.line, a.col));
		return new std::shared_ptr<Table>(std::make_shared<Table>(rows));
	});
	Class &S = m.cls("TableSelection", "A part of a Table: all of it, a row, a column, a cell or a rectangle. Its methods change how that part looks.");
	S.resource([](void *p) { delete static_cast<Sel *>(p); });
	Class *sp = &S;
	auto table = [](Args &a) { return *a.handle<std::shared_ptr<Table>>(); };
	T.method("selectAll", {}, "TableSelection", "The whole table.", [sp, table](Args &a) { return sp->make(new Sel{table(a), table(a)->SelectAll()}); });
	T.method("selectCell", {{"column", "int"}, {"row", "int"}}, "TableSelection", "One cell. A negative index counts from the end.", [sp, table](Args &a) { return sp->make(new Sel{table(a), table(a)->SelectCell((int)a.i(0), (int)a.i(1))}); });
	T.method("selectRow", {{"row", "int"}}, "TableSelection", "One row; -1 is the last.", [sp, table](Args &a) { return sp->make(new Sel{table(a), table(a)->SelectRow((int)a.i(0))}); });
	T.method("selectRows", {{"first", "int"}, {"last", "int"}}, "TableSelection", "The rows from first to last.", [sp, table](Args &a) { return sp->make(new Sel{table(a), table(a)->SelectRows((int)a.i(0), (int)a.i(1))}); });
	T.method("selectColumn", {{"column", "int"}}, "TableSelection", "One column; -1 is the last.", [sp, table](Args &a) { return sp->make(new Sel{table(a), table(a)->SelectColumn((int)a.i(0))}); });
	T.method("selectColumns", {{"first", "int"}, {"last", "int"}}, "TableSelection", "The columns from first to last.", [sp, table](Args &a) { return sp->make(new Sel{table(a), table(a)->SelectColumns((int)a.i(0), (int)a.i(1))}); });
	T.method("selectRectangle", {{"firstColumn", "int"}, {"lastColumn", "int"}, {"firstRow", "int"}, {"lastRow", "int"}}, "TableSelection", "A rectangle of cells.", [sp, table](Args &a) {
		return sp->make(new Sel{table(a), table(a)->SelectRectangle((int)a.i(0), (int)a.i(1), (int)a.i(2), (int)a.i(3))});
	});
	T.method("render", {}, "Element", "The table as an element. Call it once, after all styling.", [table](Args &a) {
		Element e = table(a)->Render();
		raisePending();
		return wrapElement(e);
	});

	const char *styleDoc = " style is a function from Element to Element, or the name of a style method without arguments (\"bold\", \"center\", ...).";
	auto deco = [&S, styleDoc](const char *name, const char *doc, void (TableSelection::*fn)(const Decorator &)) {
		std::string n = std::string("Tui.TableSelection.") + name;
		S.method(name, {{"style", "function | str"}}, "None", std::string(doc) + styleDoc, [fn, n](Args &a) {
			(a.handle<Sel>()->sel.*fn)(decoratorOf(a.v(0), n, a.line, a.col));
			raisePending();
			return Value::None();
		});
	};
	deco("decorate", "Style the selected part as one block (cells, borders and separators).", &TableSelection::Decorate);
	deco("decorateCells", "Style every selected cell.", &TableSelection::DecorateCells);
	deco("decorateBorder", "Style the border of the selection.", &TableSelection::DecorateBorder);
	deco("decorateBorderLeft", "Style the left border.", &TableSelection::DecorateBorderLeft);
	deco("decorateBorderRight", "Style the right border.", &TableSelection::DecorateBorderRight);
	deco("decorateBorderTop", "Style the top border.", &TableSelection::DecorateBorderTop);
	deco("decorateBorderBottom", "Style the bottom border.", &TableSelection::DecorateBorderBottom);
	deco("decorateSeparator", "Style the lines between the selected cells.", &TableSelection::DecorateSeparator);
	deco("decorateSeparatorVertical", "Style the vertical lines between the selected cells.", &TableSelection::DecorateSeparatorVertical);
	deco("decorateSeparatorHorizontal", "Style the horizontal lines between the selected cells.", &TableSelection::DecorateSeparatorHorizontal);
	auto alt = [&S, styleDoc](const char *name, const char *doc, void (TableSelection::*fn)(const Decorator &, int, int)) {
		std::string n = std::string("Tui.TableSelection.") + name;
		S.method(name, {{"style", "function | str"}, {"every?", "int"}, {"shift?", "int"}}, "None", std::string(doc) + " every (default 2) and shift (default 0) pick which: with 2 and 0 the 1st, 3rd, ...; with 2 and 1 the 2nd, 4th, ..." + styleDoc, [fn, n](Args &a) {
			if (a.has(1) && a.i(1) < 1)
				throw ValueError(n + ": every must be at least 1", a.line, a.col);
			(a.handle<Sel>()->sel.*fn)(decoratorOf(a.v(0), n, a.line, a.col), a.has(1) ? (int)a.i(1) : 2, a.has(2) ? (int)a.i(2) : 0);
			raisePending();
			return Value::None();
		});
	};
	alt("decorateAlternateRow", "Style every n-th row of the selection as a block.", &TableSelection::DecorateAlternateRow);
	alt("decorateAlternateColumn", "Style every n-th column of the selection as a block.", &TableSelection::DecorateAlternateColumn);
	alt("decorateCellsAlternateRow", "Style the cells of every n-th row.", &TableSelection::DecorateCellsAlternateRow);
	alt("decorateCellsAlternateColumn", "Style the cells of every n-th column.", &TableSelection::DecorateCellsAlternateColumn);
	auto line = [&S, styleDoc](const char *name, const char *doc, void (TableSelection::*plain)(BorderStyle), void (TableSelection::*styled)(BorderStyle, const Decorator &)) {
		std::string n = std::string("Tui.TableSelection.") + name;
		S.method(name, {{"border?", "str"}, {"style?", "function | str"}}, "None", std::string(doc) + " border is a border style (default \"light\")." + styleDoc, [plain, styled, n](Args &a) {
			BorderStyle st = a.has(0) ? borderStyleOf(a.s(0), n, a.line, a.col) : LIGHT;
			if (a.has(1))
				(a.handle<Sel>()->sel.*styled)(st, decoratorOf(a.v(1), n, a.line, a.col));
			else
				(a.handle<Sel>()->sel.*plain)(st);
			raisePending();
			return Value::None();
		});
	};
	line("border", "Draw a border around the selection.", &TableSelection::Border, &TableSelection::Border);
	line("borderLeft", "Draw the left border of the selection.", &TableSelection::BorderLeft, &TableSelection::BorderLeft);
	line("borderRight", "Draw the right border of the selection.", &TableSelection::BorderRight, &TableSelection::BorderRight);
	line("borderTop", "Draw the top border of the selection.", &TableSelection::BorderTop, &TableSelection::BorderTop);
	line("borderBottom", "Draw the bottom border of the selection.", &TableSelection::BorderBottom, &TableSelection::BorderBottom);
	line("separator", "Draw lines between the selected cells.", &TableSelection::Separator, &TableSelection::Separator);
	line("separatorVertical", "Draw vertical lines between the selected cells.", &TableSelection::SeparatorVertical, &TableSelection::SeparatorVertical);
	line("separatorHorizontal", "Draw horizontal lines between the selected cells.", &TableSelection::SeparatorHorizontal, &TableSelection::SeparatorHorizontal);

	Class &C = m.cls("Canvas", "A drawing area. One terminal cell holds 2 x 4 dots (Braille characters) or 2 x 2 blocks, so the canvas' own coordinates are finer than cells: a canvas of 100 x 100 takes 50 x 25 cells. The last argument of a drawing method is a color, or a cell style dict.");
	canvasClass = &C;
	C.resource([](void *p) { delete static_cast<Canvas *>(p); });
	C.ctor({{"width", "int"}, {"height", "int"}}, "A blank canvas, width x height in dots.", [](Args &a) -> void * {
		if (a.i(0) < 1 || a.i(1) < 1 || a.i(0) > 8000 || a.i(1) > 8000)
			throw ValueError("Tui.Canvas: width and height must be from 1 to 8000", a.line, a.col);
		return new Canvas((int)a.i(0), (int)a.i(1));
	});
	m.fn("canvas", {{"canvas", "Canvas | function"}, {"width?", "int"}, {"height?", "int"}}, "Element", "A canvas as an element. Given a Canvas: as it is now. Given a function: draw(canvas) is called at every redraw with a blank Canvas of the room the element gets (or width x height dots), so the picture follows the size of the window.", [](Args &a) {
		if (isInstanceOf(a.v(0), "Canvas"))
			return wrapElement(canvas(*a.handle<Canvas>(0, *canvasClass)));
		if (a.v(0).type != ValueType::FUNCTION && a.v(0).type != ValueType::NATIVE_FUNCTION)
			throw TypeError("Tui.canvas: argument 1 must be a Canvas or a function", a.line, a.col);
		if (a.has(1) != a.has(2) || (a.has(1) && (a.i(1) < 1 || a.i(2) < 1)))
			throw ValueError("Tui.canvas: give both width and height (at least 1), or neither", a.line, a.col);
		Value f = a.v(0);
		auto draw = [f](Canvas &c) {
			Value v = canvasClass->make(new Canvas(c.width(), c.height()));
			safeCall(f, {v});
			c = *static_cast<Canvas *>(canvasClass->handleOf(v, 0, 0)); // the function drew on its own copy
		};
		return wrapElement(a.has(1) ? canvas((int)a.i(1), (int)a.i(2), draw) : canvas(draw));
	});
	C.method("width", {}, "int", "Width in dots.", [](Args &a) { return Value::Int(a.handle<Canvas>()->width()); });
	C.method("height", {}, "int", "Height in dots.", [](Args &a) { return Value::Int(a.handle<Canvas>()->height()); });
	const Param STYLE{"style?", "Color | str | dict"};
	for (int block = 0; block < 2; block++) {
		std::string pre = block ? "block" : "point", what = block ? "block (half a cell high)" : "dot";
		auto name = [&](const char *suffix) { return (suffix[0] ? pre + suffix : pre); };
		C.method(name(""), {{"x", "int"}, {"y", "int"}, {"on?", "bool"}, STYLE}, "None", "Set (default) or clear one " + what + ".", [block](Args &a) {
			auto st = styleArg(a, 3, "Tui.Canvas.point");
			bool on = a.has(2) ? a.b(2) : true;
			block ? a.handle<Canvas>()->DrawBlock((int)a.i(0), (int)a.i(1), on, st) : a.handle<Canvas>()->DrawPoint((int)a.i(0), (int)a.i(1), on, st);
			return Value::None();
		});
		C.method(name("Toggle"), {{"x", "int"}, {"y", "int"}}, "None", "Flip one " + what + ".", [block](Args &a) {
			block ? a.handle<Canvas>()->DrawBlockToggle((int)a.i(0), (int)a.i(1)) : a.handle<Canvas>()->DrawPointToggle((int)a.i(0), (int)a.i(1));
			return Value::None();
		});
		C.method(name("Line"), {{"x1", "int"}, {"y1", "int"}, {"x2", "int"}, {"y2", "int"}, STYLE}, "None", "A line of " + pre + "s.", [block](Args &a) {
			auto st = styleArg(a, 4, "Tui.Canvas.line");
			block ? a.handle<Canvas>()->DrawBlockLine((int)a.i(0), (int)a.i(1), (int)a.i(2), (int)a.i(3), st) : a.handle<Canvas>()->DrawPointLine((int)a.i(0), (int)a.i(1), (int)a.i(2), (int)a.i(3), st);
			return Value::None();
		});
		C.method(name("Circle"), {{"x", "int"}, {"y", "int"}, {"radius", "int"}, STYLE, {"filled?", "bool"}}, "None", "A circle of " + pre + "s around (x, y); filled false (default) draws the outline.", [block](Args &a) {
			auto st = styleArg(a, 3, "Tui.Canvas.circle");
			auto *cv = a.handle<Canvas>();
			int x = (int)a.i(0), y = (int)a.i(1), r = (int)a.i(2);
			bool fill = a.has(4) && a.b(4);
			if (block)
				fill ? cv->DrawBlockCircleFilled(x, y, r, st) : cv->DrawBlockCircle(x, y, r, st);
			else
				fill ? cv->DrawPointCircleFilled(x, y, r, st) : cv->DrawPointCircle(x, y, r, st);
			return Value::None();
		});
		C.method(name("Ellipse"), {{"x", "int"}, {"y", "int"}, {"radiusX", "int"}, {"radiusY", "int"}, STYLE, {"filled?", "bool"}}, "None", "An ellipse of " + pre + "s around (x, y).", [block](Args &a) {
			auto st = styleArg(a, 4, "Tui.Canvas.ellipse");
			auto *cv = a.handle<Canvas>();
			int x = (int)a.i(0), y = (int)a.i(1), r1 = (int)a.i(2), r2 = (int)a.i(3);
			bool fill = a.has(5) && a.b(5);
			if (block)
				fill ? cv->DrawBlockEllipseFilled(x, y, r1, r2, st) : cv->DrawBlockEllipse(x, y, r1, r2, st);
			else
				fill ? cv->DrawPointEllipseFilled(x, y, r1, r2, st) : cv->DrawPointEllipse(x, y, r1, r2, st);
			return Value::None();
		});
	}
	C.method("text", {{"x", "int"}, {"y", "int"}, {"text", "str"}, STYLE}, "None", "Write text; its first character is in the cell that holds dot (x, y).", [](Args &a) {
		a.handle<Canvas>()->DrawText((int)a.i(0), (int)a.i(1), a.s(2), styleArg(a, 3, "Tui.Canvas.text"));
		return Value::None();
	});
	C.method("style", {{"x", "int"}, {"y", "int"}, {"style", "Color | str | dict"}}, "None", "Change the look of the cell that holds dot (x, y) without changing what is drawn there.", [](Args &a) {
		a.handle<Canvas>()->Style((int)a.i(0), (int)a.i(1), styleArg(a, 2, "Tui.Canvas.style"));
		return Value::None();
	});
	C.method("cell", {{"x", "int"}, {"y", "int"}, {"style", "dict"}}, "None", "Put a whole cell (a cell style dict with \"char\") at the cell that holds dot (x, y).", [](Args &a) {
		Cell cell;
		stylizerOf(a.v(2), "Tui.Canvas.cell", a.line, a.col)(cell);
		a.handle<Canvas>()->DrawCell((int)a.i(0), (int)a.i(1), cell);
		return Value::None();
	});
	C.method("surface", {{"x", "int"}, {"y", "int"}, {"surface", "Surface"}}, "None", "Copy a Surface (a drawn element) onto the canvas, its top left at the cell that holds dot (x, y).", [](Args &a) {
		a.handle<Canvas>()->DrawSurface((int)a.i(0), (int)a.i(1), *a.handle<Screen>(2, *surfaceClass));
		return Value::None();
	});
	C.method("cellAt", {{"x", "int"}, {"y", "int"}}, "str", "The character of the cell with cell coordinates (x, y) (not dots).", [](Args &a) { return Value::String(a.handle<Canvas>()->GetCell((int)a.i(0), (int)a.i(1)).character); });
}
