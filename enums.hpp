// the tables behind the enums of the Tui library
#pragma once
#include "tui.hpp"
#include <ftxui/component/animation.hpp>

struct KeyName {
	const char *name;
	ftxui::Event event;
};
const std::vector<KeyName> &keys(); // Key.<name> has the value of its 1-based position
long long keyOf(const ftxui::Event &e);
const std::vector<std::pair<const char *, float (*)(float)>> &easings(); // Easing member = position
ftxui::animation::easing::Function easingOf(long long v);
