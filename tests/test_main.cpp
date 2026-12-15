/*
    test_main.cpp : main() of the unit tests, with a readable output.

    It replaces gtest_main.cc and the default gtest printer (the "[ RUN ]" /
    "[ OK ]" lines) by one block per test, grouped in numbered sections.
    The exit code is 0 when every test passes, non-zero otherwise.
*/

#include <gtest/gtest.h>

#include <iostream>
#include <string>

#include "test_report.hpp"

static const std::string BAR(78, '=');
static const std::string THIN(78, '-');

class ReadableListener : public ::testing::EmptyTestEventListener {
	int testNumber = 0;
	int sectionNumber = 0;

	// Section title: registered by the test files, or the group name by default.
	void OnTestSuiteStart(const ::testing::TestSuite& suite) override {
		std::string group = suite.name();
		std::string title = sectionTitles().count(group) ? sectionTitles()[group] : group;
		sectionNumber++;
		std::cout << "\n" << blue(BAR) << "\n"
		          << blue(" SECTION " + std::to_string(sectionNumber) + " : " + title)
		          << "  (" << suite.test_to_run_count() << " tests)\n"
		          << blue(BAR) << "\n" << std::endl;
	}

	void OnTestStart(const ::testing::TestInfo& info) override {
		testNumber++;
		g_testChecks = 0;
		std::cout << THIN << "\n"
		          << " TEST " << testNumber << "/" << ::testing::UnitTest::GetInstance()->test_to_run_count()
		          << " : " << info.test_suite_name() << "." << info.name() << "\n"
		          << THIN << "\n" << std::endl;
	}

	// A failed gtest assertion: where it is. (The details are already printed by CHECK.)
	void OnTestPartResult(const ::testing::TestPartResult& result) override {
		if (result.failed()) {
			std::cout << "  " << red("!! failure at ") << result.file_name() << ":" << result.line_number()
			          << "\n" << std::endl;
		}
	}

	void OnTestEnd(const ::testing::TestInfo& info) override {
		std::cout << "  " << (info.result()->Passed() ? green("==> TEST PASSED") : red("==> TEST FAILED"))
		          << "\n\n" << std::endl;
	}
};

int main(int argc, char** argv) {
	::testing::InitGoogleTest(&argc, argv);

	// remove the default printer, use ours
	::testing::TestEventListeners& listeners = ::testing::UnitTest::GetInstance()->listeners();
	delete listeners.Release(listeners.default_result_printer());
	listeners.Append(new ReadableListener);

	std::cout << "\n" << BAR << "\n"
	          << " PREFIX TREE UNIT TESTS\n" << BAR << "\n\n"
	          << " Words used below:\n"
	          << "   key      the key of a message (for example \"user.create\")\n"
	          << "   prefix   the filter a consumer subscribed with (for example \"user\")\n"
	          << "   rule     a consumer receives a message when its prefix is the BEGINNING\n"
	          << "            of the key; an empty prefix receives every message\n\n"
	          << " Each check prints the scenario, what the result MUST be (expected),\n"
	          << " what the code really returned (got), and OK or FAIL.\n"
	          << " A test passes only if all its checks are OK.\n" << std::endl;

	int code = RUN_ALL_TESTS();

	::testing::UnitTest* ut = ::testing::UnitTest::GetInstance();
	std::cout << BAR << "\n SUMMARY\n" << BAR << "\n\n"
	          << "   tests  : " << ut->successful_test_count() << " passed, " << ut->failed_test_count() << " failed (out of "
	          << ut->test_to_run_count() << ")\n"
	          << "   checks : " << (g_checks - g_failed) << " OK, " << g_failed << " FAIL (out of " << g_checks << ")\n\n"
	          << "   " << (code == 0 ? green("ALL TESTS PASSED") : red("SOME TESTS FAILED")) << "\n" << std::endl;
	return code;
}
