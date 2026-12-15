#pragma once

/*
    test_report.hpp : helpers that make the output of the unit tests readable.

    A test file uses only three things:

        what("one sentence: what this test checks");
        CHECK("scenario of this check", expected value, value returned by the code);
        static SectionTitle title("GroupName", "Title of the section");

    CHECK prints the scenario, the expected value, the obtained value and OK/FAIL,
    also when it passes (gtest alone prints nothing in that case), and makes the
    test fail when the two values differ.
    The layout of the whole output (sections, one block per test, summary) is done
    by tests/test_main.cpp.
*/

#include <gtest/gtest.h>
#include <unistd.h>

#include <cstdlib>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

typedef std::vector<std::string> Names;

// ---------------------------------------------------------------------------
// Counters and colors
// ---------------------------------------------------------------------------

inline int g_checks = 0;        // checks run in all the tests
inline int g_failed = 0;        // checks that failed
inline int g_testChecks = 0;    // checks run in the current test (reset by the listener)

// Colors only when the output is a terminal (not when it is redirected to a file)
// and when the NO_COLOR variable is not set.
inline bool useColor() {
	static const bool color = isatty(STDOUT_FILENO) && std::getenv("NO_COLOR") == nullptr;
	return color;
}

inline std::string paint(const char* code, const std::string& text) {
	if (!useColor()) {
		return text;
	}
	return std::string("\033[") + code + "m" + text + "\033[0m";
}

inline std::string green(const std::string& s)  { return paint("1;32", s); }
inline std::string red(const std::string& s)    { return paint("1;31", s); }
inline std::string blue(const std::string& s)   { return paint("1;34", s); }
inline std::string yellow(const std::string& s) { return paint("1;33", s); }
inline std::string dim(const std::string& s)    { return paint("2", s); }

// ---------------------------------------------------------------------------
// Titles of the sections (one per gtest group)
// ---------------------------------------------------------------------------

inline std::map<std::string, std::string>& sectionTitles() {
	static std::map<std::string, std::string> titles;
	return titles;
}

struct SectionTitle {
	SectionTitle(const std::string& group, const std::string& title) {
		sectionTitles()[group] = title;
	}
};

// ---------------------------------------------------------------------------
// Formatting of the values shown in "expected" and "got"
// ---------------------------------------------------------------------------

// Strings: between quotes, non-printable bytes written as \xNN (binary keys).
inline std::string fmt(const std::string& s) {
	std::ostringstream out;
	out << '"';
	for (std::size_t i = 0; i < s.size(); i++) {
		unsigned char c = static_cast<unsigned char>(s[i]);
		if (c >= 32 && c < 127) {
			out << static_cast<char>(c);
		} else {
			static const char* hex = "0123456789abcdef";
			out << "\\x" << hex[c >> 4] << hex[c & 15];
		}
	}
	out << '"';
	return out.str();
}

// List of consumers: {c1, c2}   ({} = nobody)
inline std::string fmt(const Names& v) {
	std::string out = "{";
	for (std::size_t i = 0; i < v.size(); i++) {
		if (i > 0) {
			out += ", ";
		}
		out += v[i];
	}
	return out + "}";
}

// Numbers and booleans.
template <typename T>
inline std::string fmt(const T& value) {
	std::ostringstream out;
	out << std::boolalpha << value;
	return out.str();
}

// ---------------------------------------------------------------------------
// what() and CHECK()
// ---------------------------------------------------------------------------

// One sentence at the top of every test: what it is about.
inline void what(const std::string& text) {
	std::cout << "  " << yellow("What is tested") << " : " << text << "\n" << std::endl;
}

template <typename E, typename A>
inline void report(const char* file, int line, const std::string& label, const E& expected, const A& actual) {
	bool ok = (expected == actual);
	g_checks++;
	g_testChecks++;
	if (!ok) {
		g_failed++;
	}
	std::cout << "  " << blue("Check " + std::to_string(g_testChecks)) << " : " << label << "\n"
	          << "      expected : " << fmt(expected) << "\n"
	          << "      got      : " << fmt(actual) << "\n"
	          << "      result   : " << (ok ? green("OK") : red("FAIL")) << "\n"
	          << std::endl;
	if (!ok) {
		ADD_FAILURE_AT(file, line) << "check failed: " << label;
	}
}

// CHECK("scenario", expected value, value returned by the code)
#define CHECK(label, expected, actual) report(__FILE__, __LINE__, label, expected, actual)
