// Table (a grid with borders and per-part styles) and Canvas (drawing with dots and blocks).
#include "tui.hpp"
#include "enums.hpp"
using namespace ymmlib;
using namespace ftxui;

Class *canvasClass = nullptr;

struct TableV { // the table and its size, to check an index before FTXUI wraps it around
	std::shared_ptr<Table> table;
	int rows = 0, cols = 0;
};
struct Sel { // a part of a table; keeps the table alive
	std::shared_ptr<Table> table;
	TableSelection sel;
};
// the last argument of a canvas call: a color, a Cell, or a dict of cell attributes
static std::function<void(Cell &)> styleArg(Args &a, size_t i, const std::string &fn) {
	if (!a.has(i))
		return [](Cell &) {};
	return stylizerOf(a.v(i), fn, a.line, a.col);
}

void registerTable(Module &m) {
	Class &T = m.cls("Table", "A grid of cells with borders, separators and styles for rows, columns and single cells. Select a part, style it, then take to_element().");
	T.resource([](void *p) { delete static_cast<TableV *>(p); });
	T.ctor({{"rows", "list[list[" T_ELEMENT "]]"}}, "A table from a list of rows; a cell is a str or an Element.", [](Args &a) -> void * {
		std::vector<std::vector<Element>> rows;
		int cols = 0;
		for (const auto &r : static_cast<ListObject *>(a.v(0).ref.get())->elements) {
			if (r.type != ValueType::LIST)
				throw TypeError("Tui.Table: every row must be a list, got " + typeOf(r), a.line, a.col);
			rows.push_back(elementsOf(r, "Tui.Table", a.line, a.col));
			cols = std::max(cols, (int)rows.back().size());
		}
		if (rows.empty() || cols == 0)
			throw ValueError("Tui.Table: a table needs at least one row with one cell", a.line, a.col);
		auto *t = new TableV{std::make_shared<Table>(rows), (int)rows.size(), cols};
		return t;
	});
	Class &S = m.cls("TableSelection", "A part of a Table: all of it, a row, a column, a cell or a rectangle. Its methods change how that part looks.");
	S.resource([](void *p) { delete static_cast<Sel *>(p); });
	Class *sp = &S;
	auto table = [](Args &a) { return a.handle<TableV>()->table; };
	// an index counts from the start (0 ...) or the end (-1 ...); one beyond the table raises
	auto idx = [](Args &a, size_t i, int n, const char *what, const char *fn) {
		long long v = a.i(i);
		if (v < -n || v >= n)
			throw IndexError(std::string("Tui.Table.") + fn + ": " + what + " " + std::to_string(v) + " is outside the table (" + std::to_string(n) + " " + what + "s; negative counts from the end)", a.line, a.col);
		return (int)v;
	};
	T.method("select_all", {}, "TableSelection", "The whole table.", [sp, table](Args &a) { return sp->make(new Sel{table(a), table(a)->SelectAll()}); });
	T.method("select_cell", {{"column", "int"}, {"row", "int"}}, "TableSelection", "One cell. A negative index counts from the end.", [sp, idx](Args &a) {
		auto *v = a.handle<TableV>();
		int c = idx(a, 0, v->cols, "column", "select_cell"), r = idx(a, 1, v->rows, "row", "select_cell");
		return sp->make(new Sel{v->table, v->table->SelectCell(c, r)});
	});
	T.method("select_row", {{"row", "int"}}, "TableSelection", "One row; -1 is the last.", [sp, idx](Args &a) {
		auto *v = a.handle<TableV>();
		return sp->make(new Sel{v->table, v->table->SelectRow(idx(a, 0, v->rows, "row", "select_row"))});
	});
	T.method("select_rows", {{"first", "int"}, {"last", "int"}}, "TableSelection", "The rows from first to last.", [sp, idx](Args &a) {
		auto *v = a.handle<TableV>();
		int f = idx(a, 0, v->rows, "row", "select_rows"), l = idx(a, 1, v->rows, "row", "select_rows");
		return sp->make(new Sel{v->table, v->table->SelectRows(f, l)});
	});
	T.method("select_column", {{"column", "int"}}, "TableSelection", "One column; -1 is the last.", [sp, idx](Args &a) {
		auto *v = a.handle<TableV>();
		return sp->make(new Sel{v->table, v->table->SelectColumn(idx(a, 0, v->cols, "column", "select_column"))});
	});
	T.method("select_columns", {{"first", "int"}, {"last", "int"}}, "TableSelection", "The columns from first to last.", [sp, idx](Args &a) {
		auto *v = a.handle<TableV>();
		int f = idx(a, 0, v->cols, "column", "select_columns"), l = idx(a, 1, v->cols, "column", "select_columns");
		return sp->make(new Sel{v->table, v->table->SelectColumns(f, l)});
	});
	T.method("select_rectangle", {{"first_column", "int"}, {"last_column", "int"}, {"first_row", "int"}, {"last_row", "int"}}, "TableSelection", "A rectangle of cells.", [sp, idx](Args &a) {
		auto *v = a.handle<TableV>();
		int c1 = idx(a, 0, v->cols, "column", "select_rectangle"), c2 = idx(a, 1, v->cols, "column", "select_rectangle"), r1 = idx(a, 2, v->rows, "row", "select_rectangle"), r2 = idx(a, 3, v->rows, "row", "select_rectangle");
		return sp->make(new Sel{v->table, v->table->SelectRectangle(c1, c2, r1, r2)});
	});
	T.method("to_element", {}, "Element", "The table as an element. Call it once, after all styling.", [table](Args &a) {
		Element e = table(a)->Render();
		raisePending();
		return wrapElement(e);
	});

	const char *styleDoc = " style is a Style member (Style.BOLD, ...) or a function from Element to Element.";
	auto deco = [&S, styleDoc](const char *name, const char *doc, void (TableSelection::*fn)(const Decorator &)) {
		std::string n = std::string("Tui.TableSelection.") + name;
		S.method(name, {{"style", T_STYLE}}, "None", std::string(doc) + styleDoc, [fn, n](Args &a) {
			(a.handle<Sel>()->sel.*fn)(decoratorOf(a.v(0), n, a.line, a.col));
			raisePending();
			return Value::None();
		});
	};
	deco("decorate", "Style the selected part as one block (cells, borders and separators).", &TableSelection::Decorate);
	deco("decorate_cells", "Style every selected cell.", &TableSelection::DecorateCells);
	deco("decorate_border", "Style the border of the selection.", &TableSelection::DecorateBorder);
	deco("decorate_border_left", "Style the left border.", &TableSelection::DecorateBorderLeft);
	deco("decorate_border_right", "Style the right border.", &TableSelection::DecorateBorderRight);
	deco("decorate_border_top", "Style the top border.", &TableSelection::DecorateBorderTop);
	deco("decorate_border_bottom", "Style the bottom border.", &TableSelection::DecorateBorderBottom);
	deco("decorate_separator", "Style the lines between the selected cells.", &TableSelection::DecorateSeparator);
	deco("decorate_separator_vertical", "Style the vertical lines between the selected cells.", &TableSelection::DecorateSeparatorVertical);
	deco("decorate_separator_horizontal", "Style the horizontal lines between the selected cells.", &TableSelection::DecorateSeparatorHorizontal);
	auto alt = [&S, styleDoc](const char *name, const char *doc, void (TableSelection::*fn)(const Decorator &, int, int)) {
		std::string n = std::string("Tui.TableSelection.") + name;
		S.method(name, {{"style", T_STYLE}, {"every?", "int"}, {"shift?", "int"}}, "None", std::string(doc) + " every (default 2) and shift (default 0) pick which: with 2 and 0 the 1st, 3rd, ...; with 2 and 1 the 2nd, 4th, ..." + styleDoc, [fn, n](Args &a) {
			if (a.has(1) && a.i(1) < 1)
				throw ValueError(n + ": every must be at least 1", a.line, a.col);
			(a.handle<Sel>()->sel.*fn)(decoratorOf(a.v(0), n, a.line, a.col), a.has(1) ? (int)a.i(1) : 2, a.has(2) ? (int)a.i(2) : 0);
			raisePending();
			return Value::None();
		});
	};
	alt("decorate_alternate_row", "Style every n-th row of the selection as a block.", &TableSelection::DecorateAlternateRow);
	alt("decorate_alternate_column", "Style every n-th column of the selection as a block.", &TableSelection::DecorateAlternateColumn);
	alt("decorate_cells_alternate_row", "Style the cells of every n-th row.", &TableSelection::DecorateCellsAlternateRow);
	alt("decorate_cells_alternate_column", "Style the cells of every n-th column.", &TableSelection::DecorateCellsAlternateColumn);
	auto line = [&S, styleDoc](const char *name, const char *doc, void (TableSelection::*plain)(BorderStyle), void (TableSelection::*styled)(BorderStyle, const Decorator &)) {
		std::string n = std::string("Tui.TableSelection.") + name;
		S.method(name, {{"border?", "BorderStyle"}, {"style?", T_STYLE}}, "None", std::string(doc) + " border is a BorderStyle (default LIGHT)." + styleDoc, [plain, styled, n](Args &a) {
			BorderStyle st = a.has(0) ? borderStyleOf(a.i(0)) : LIGHT;
			if (a.has(1))
				(a.handle<Sel>()->sel.*styled)(st, decoratorOf(a.v(1), n, a.line, a.col));
			else
				(a.handle<Sel>()->sel.*plain)(st);
			raisePending();
			return Value::None();
		});
	};
	line("border", "Draw a border around the selection.", &TableSelection::Border, &TableSelection::Border);
	line("border_left", "Draw the left border of the selection.", &TableSelection::BorderLeft, &TableSelection::BorderLeft);
	line("border_right", "Draw the right border of the selection.", &TableSelection::BorderRight, &TableSelection::BorderRight);
	line("border_top", "Draw the top border of the selection.", &TableSelection::BorderTop, &TableSelection::BorderTop);
	line("border_bottom", "Draw the bottom border of the selection.", &TableSelection::BorderBottom, &TableSelection::BorderBottom);
	line("separator", "Draw lines between the selected cells.", &TableSelection::Separator, &TableSelection::Separator);
	line("separator_vertical", "Draw vertical lines between the selected cells.", &TableSelection::SeparatorVertical, &TableSelection::SeparatorVertical);
	line("separator_horizontal", "Draw horizontal lines between the selected cells.", &TableSelection::SeparatorHorizontal, &TableSelection::SeparatorHorizontal);

	Class &C = m.cls("Canvas", "A drawing area. One terminal cell holds 2 x 4 dots (Braille characters) or 2 x 2 blocks, so the canvas' own coordinates are finer than cells: a canvas of 100 x 100 takes 50 x 25 cells. The last argument of a drawing method is a color, or a cell style dict.");
	canvasClass = &C;
	C.resource([](void *p) { delete static_cast<Canvas *>(p); });
	C.ctor({{"width", "int"}, {"height", "int"}}, "A blank canvas, width x height in dots.", [](Args &a) -> void * {
		if (a.i(0) < 1 || a.i(1) < 1 || a.i(0) > 8000 || a.i(1) > 8000)
			throw ValueError("Tui.Canvas: width and height must be from 1 to 8000", a.line, a.col);
		return new Canvas((int)a.i(0), (int)a.i(1));
	});
	C.staticFn("drawn_by", {{"draw", "function[(Canvas) -> None]"}, {"width?", "int"}, {"height?", "int"}}, "Element", "An element drawn by a function: draw(canvas) is called at every redraw with a blank Canvas of the room the element gets (or width x height dots), so the picture follows the size of the window.", [](Args &a) {
		if (a.has(1) != a.has(2) || (a.has(1) && (a.i(1) < 1 || a.i(2) < 1)))
			throw ValueError("Tui.Canvas.drawn_by: give both width and height (at least 1), or neither", a.line, a.col);
		Value f = a.v(0);
		auto draw = [f](Canvas &c) {
			Value v = canvasClass->make(new Canvas(c.width(), c.height()));
			safeCall(f, {v});
			c = *static_cast<Canvas *>(canvasClass->handleOf(v, 0, 0)); // the function drew on its own copy
		};
		return wrapElement(a.has(1) ? canvas((int)a.i(1), (int)a.i(2), draw) : canvas(draw));
	});
	C.method("to_element", {}, "Element", "The canvas as an element, as it is now.", [](Args &a) { return wrapElement(canvas(*a.handle<Canvas>())); });
	C.method("width", {}, "int", "Width in dots.", [](Args &a) { return Value::Int(a.handle<Canvas>()->width()); });
	C.method("height", {}, "int", "Height in dots.", [](Args &a) { return Value::Int(a.handle<Canvas>()->height()); });
	const Param STYLE{"style?", T_CELLSTYLE};
	// coordinates outside the canvas are clipped, but a huge one would make a line or circle run for ages
	auto lim = [](Args &a, size_t from, size_t to, const char *fn) {
		for (size_t i = from; i < to; i++)
			if (a.i(i) < -100000 || a.i(i) > 100000)
				throw ValueError(std::string("Tui.Canvas.") + fn + ": coordinates and sizes must be within -100000 and 100000, got " + std::to_string(a.i(i)), a.line, a.col);
	};
	for (int block = 0; block < 2; block++) {
		std::string pre = block ? "block" : "point", what = block ? "block (half a cell high)" : "dot";
		auto name = [&](const char *suffix) { return (suffix[0] ? pre + suffix : pre); };
		C.method(name(""), {{"x", "int"}, {"y", "int"}, {"on?", "bool"}, STYLE}, "None", "Set (default) or clear one " + what + ".", [block, lim](Args &a) {
			lim(a, 0, 2, "point");
			auto st = styleArg(a, 3, "Tui.Canvas.point");
			bool on = a.has(2) ? a.b(2) : true;
			block ? a.handle<Canvas>()->DrawBlock((int)a.i(0), (int)a.i(1), on, st) : a.handle<Canvas>()->DrawPoint((int)a.i(0), (int)a.i(1), on, st);
			return Value::None();
		});
		C.method(name("_toggle"), {{"x", "int"}, {"y", "int"}}, "None", "Flip one " + what + ".", [block, lim](Args &a) {
			lim(a, 0, 2, "toggle");
			block ? a.handle<Canvas>()->DrawBlockToggle((int)a.i(0), (int)a.i(1)) : a.handle<Canvas>()->DrawPointToggle((int)a.i(0), (int)a.i(1));
			return Value::None();
		});
		C.method(name("_line"), {{"x1", "int"}, {"y1", "int"}, {"x2", "int"}, {"y2", "int"}, STYLE}, "None", "A line of " + pre + "s.", [block, lim](Args &a) {
			lim(a, 0, 4, "line");
			auto st = styleArg(a, 4, "Tui.Canvas.line");
			block ? a.handle<Canvas>()->DrawBlockLine((int)a.i(0), (int)a.i(1), (int)a.i(2), (int)a.i(3), st) : a.handle<Canvas>()->DrawPointLine((int)a.i(0), (int)a.i(1), (int)a.i(2), (int)a.i(3), st);
			return Value::None();
		});
		C.method(name("_circle"), {{"x", "int"}, {"y", "int"}, {"radius", "int"}, STYLE, {"filled?", "bool"}}, "None", "A circle of " + pre + "s around (x, y); filled false (default) draws the outline.", [block, lim](Args &a) {
			lim(a, 0, 3, "circle");
			if (a.i(2) < 0)
				throw ValueError("Tui.Canvas.circle: radius must not be negative", a.line, a.col);
			if (a.i(2) > 500) // FTXUI's ellipse routine does not end for radii of about 1000 and more
				throw ValueError("Tui.Canvas.circle: radius must be at most 500", a.line, a.col);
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
		C.method(name("_ellipse"), {{"x", "int"}, {"y", "int"}, {"radius_x", "int"}, {"radius_y", "int"}, STYLE, {"filled?", "bool"}}, "None", "An ellipse of " + pre + "s around (x, y).", [block, lim](Args &a) {
			lim(a, 0, 4, "ellipse");
			if (a.i(2) < 0 || a.i(3) < 0)
				throw ValueError("Tui.Canvas.ellipse: radii must not be negative", a.line, a.col);
			if (a.i(2) > 500 || a.i(3) > 500) // FTXUI's ellipse routine overflows an int and does not end for larger ones
				throw ValueError("Tui.Canvas.ellipse: radii must be at most 500", a.line, a.col);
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
	C.method("text", {{"x", "int"}, {"y", "int"}, {"text", "str"}, STYLE}, "None", "Write text; its first character is in the cell that holds dot (x, y).", [lim](Args &a) {
		lim(a, 0, 2, "text");
		a.handle<Canvas>()->DrawText((int)a.i(0), (int)a.i(1), a.s(2), styleArg(a, 3, "Tui.Canvas.text"));
		return Value::None();
	});
	C.method("style", {{"x", "int"}, {"y", "int"}, {"style", T_CELLSTYLE}}, "None", "Change the look of the cell that holds dot (x, y) without changing what is drawn there.", [lim](Args &a) {
		lim(a, 0, 2, "style");
		a.handle<Canvas>()->Style((int)a.i(0), (int)a.i(1), styleArg(a, 2, "Tui.Canvas.style"));
		return Value::None();
	});
	C.method("cell", {{"x", "int"}, {"y", "int"}, {"cell", "Cell | dict[str, " T_COLOR " | str | bool]"}}, "None", "Put a whole cell (a Cell, or a dict of attributes with \"character\") at the cell that holds dot (x, y).", [lim](Args &a) {
		lim(a, 0, 2, "cell");
		Cell cell;
		stylizerOf(a.v(2), "Tui.Canvas.cell", a.line, a.col)(cell);
		a.handle<Canvas>()->DrawCell((int)a.i(0), (int)a.i(1), cell);
		return Value::None();
	});
	C.method("screen", {{"x", "int"}, {"y", "int"}, {"screen", "Screen"}}, "None", "Copy a Screen (a drawn element) onto the canvas, its top left at the cell that holds dot (x, y).", [lim](Args &a) {
		lim(a, 0, 2, "screen");
		a.handle<Canvas>()->DrawSurface((int)a.i(0), (int)a.i(1), *a.handle<Screen>(2, *screenClass));
		return Value::None();
	});
	C.method("cell_at", {{"x", "int"}, {"y", "int"}}, "str", "The character of the cell with cell coordinates (x, y) (not dots).", [lim](Args &a) {
		lim(a, 0, 2, "cell_at");
		return Value::String(a.handle<Canvas>()->GetCell((int)a.i(0), (int)a.i(1)).character);
	});
}
