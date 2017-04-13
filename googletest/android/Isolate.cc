/*
 * Copyright (C) 2017 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <string>
#include <tuple>
#include <vector>

#include <gtest/gtest.h>

#include "Color.h"
#include "Isolate.h"
#include "Log.h"
#include "NanoTime.h"
#include "Test.h"

static int g_signal = 0;

static void SignalHandler(int sig) {
  g_signal = sig;
}

static void RegisterSignalHandler() {
  sighandler_t ret = signal(SIGINT, SignalHandler);
  if (ret == SIG_ERR) {
    ERROR("Setting up SIGINT handler failed: %s\n", strerror(errno));
    exit(1);
  }
  ret = signal(SIGQUIT, SignalHandler);
  if (ret == SIG_ERR) {
    ERROR("Setting up SIGQUIT handler failed: %s\n", strerror(errno));
    exit(1);
  }
}

static void UnregisterSignalHandler() {
  sighandler_t ret = signal(SIGINT, SIG_DFL);
  if (ret == SIG_ERR) {
    ERROR("Disabling SIGINT handler failed: %s\n", strerror(errno));
    exit(1);
  }
  ret = signal(SIGQUIT, SIG_DFL);
  if (ret == SIG_ERR) {
    ERROR("Disabling SIGQUIT handler failed: %s\n", strerror(errno));
    exit(1);
  }
}

static std::string BuildString(size_t value, const char* name, bool uppercase = false) {
  std::string string(std::to_string(value) + name);
  if (value != 1) {
    if (uppercase) {
      string += 'S';
    } else {
      string += 's';
    }
  }
  return string;
}

void Isolate::EnumerateTests() {
  // Only apply --gtest_filter if present. This is the only option
  // that changes what tests are listed.
  std::string command(child_args_[0]);
  if (!options_.filter().empty()) {
    command += " --gtest_filter=" + options_.filter();
  }
  command += " --gtest_list_tests";
  FILE* fp = popen(command.c_str(), "r");
  if (fp == nullptr) {
    ERROR("Unexpected failure from popen: %s\n", strerror(errno));
    exit(1);
  }

  bool skip_until_next_case = false;
  std::string case_name;
  char* line = nullptr;
  size_t line_len;
  bool new_case = false;
  while (getline(&line, &line_len, fp) > 0) {
    if (line[0] != ' ') {
      // This is the case name.
      char* end;
      if ((end = strchr(line, ' ')) != nullptr || (end = strchr(line, '\n')) != nullptr) {
        *end = '\0';
      }

      if (!options_.allow_disabled_tests() && strncmp(line, "DISABLED_", 9) == 0) {
        // This whole set of tests have been disabled, skip them all.
        skip_until_next_case = true;
      } else {
        case_name = line;
        new_case = true;
        skip_until_next_case = false;
      }
    } else if (line[0] == ' ' && line[1] == ' ') {
      if (!skip_until_next_case) {
        char* end;
        if ((end = strchr(&line[2], ' ')) != nullptr || (end = strchr(&line[2], '\n')) != nullptr) {
          *end = '\0';
        }
        if (options_.allow_disabled_tests() || strncmp(&line[2], "DISABLED_", 9) != 0) {
          tests_.push_back(std::make_tuple(case_name, &line[2]));
          total_tests_++;
          if (new_case) {
            // Only increment the number of cases when we find at least one test
            // for the cases.
            total_cases_++;
            new_case = false;
          }
        } else {
          total_disable_tests_++;
        }
      } else {
        total_disable_tests_++;
      }
    } else {
      printf("Unexpected output from test listing.\nCommand:\n%s\nLine:\n%s\n", command.c_str(),
             line);
      exit(1);
    }
  }
  free(line);
  if (pclose(fp) == -1) {
    ERROR("Unexpected failure from pclose: %s\n", strerror(errno));
    exit(1);
  }
}

void Isolate::ChildProcessFn(const std::tuple<std::string, std::string>& test) {
  // Make sure the filter is only coming from our command-line option.
  unsetenv("GTEST_FILTER");

  // Add the filter argument.
  std::vector<const char*> args(child_args_);
  std::string filter("--gtest_filter=" + GetTestName(test));
  args.push_back(filter.c_str());

  int argc = args.size();
  // Add the null terminator.
  args.push_back(nullptr);
  ::testing::InitGoogleTest(&argc, const_cast<char**>(args.data()));
  exit(RUN_ALL_TESTS());
}

void Isolate::LaunchTests(size_t* test_index) {
  while (running_.size() != options_.job_count() && *test_index < tests_.size()) {
    int fds[2];
    if (pipe(fds) == -1) {
      ERROR("Unexpected failure from pipe: %s\n", strerror(errno));
      exit(1);
    }
    if (fcntl(fds[0], F_SETFL, O_NONBLOCK) == -1) {
      ERROR("Unexpected failure from fcntl: %s\n", strerror(errno));
      exit(1);
    }
    pid_t pid = fork();
    if (pid == -1) {
      ERROR("Unexpected failure from fork: %s\n", strerror(errno));
      exit(1);
    }
    if (pid == 0) {
      close(fds[0]);
      close(STDOUT_FILENO);
      close(STDERR_FILENO);
      if (dup2(fds[1], STDOUT_FILENO) == -1) {
        exit(1);
      }
      if (dup2(fds[1], STDERR_FILENO) == -1) {
        exit(1);
      }
      UnregisterSignalHandler();
      ChildProcessFn(tests_[*test_index]);
      exit(1);
    }
    close(fds[1]);
    auto pair = running_.emplace(pid, Test(tests_[*test_index], fds[0]));
    running_by_name_[pair.first->second.name()] = &pair.first->second;
    ++*test_index;
  }
}

void Isolate::ReadTestsOutput() {
  std::vector<char> buffer(4096);
  for (auto& entry : running_) {
    Test& test = entry.second;
    if (test.fd() == -1) {
      continue;
    }
    while (true) {
      ssize_t bytes = TEMP_FAILURE_RETRY(read(test.fd(), buffer.data(), buffer.size() - 1));
      if (bytes < 0) {
        if (errno == EAGAIN) {
          // Nothing left to read since this is a non-blocking fd.
          break;
        }
        ERROR("Unexpected failure from read: %s\n", strerror(errno));
        exit(1);
      }
      if (bytes == 0) {
        test.CloseFd();
        break;
      } else {
        buffer[bytes] = '\0';
        test.AppendOutput(buffer.data());
      }
    }
  }
}

size_t Isolate::CheckTestsFinished() {
  size_t finished_tests = 0;
  int status;
  pid_t pid;
  while ((pid = TEMP_FAILURE_RETRY(waitpid(-1, &status, WNOHANG))) > 0) {
    auto entry = running_.find(pid);
    if (entry == running_.end()) {
      ERROR("Pid %d was not spawned by the isolation framework.\n", pid);
      exit(1);
    }

    Test* test = &entry->second;
    test->Stop();

    // Read any leftover data.
    test->ReadUntilClosed();
    if (test->result() == TEST_NONE) {
      if (WIFSIGNALED(status)) {
        std::string output(test->name() + " terminated by signal: " + strsignal(WTERMSIG(status)) +
                           ".\n");
        test->AppendOutput(output);
        test->set_result(TEST_FAIL);
      } else {
        int exit_code = WEXITSTATUS(status);
        if (exit_code != 0) {
          std::string output(test->name() + " exited with exitcode " + std::to_string(exit_code) +
                             ".\n");
          test->AppendOutput(output);
          test->set_result(TEST_FAIL);
        } else {
          test->set_result(TEST_PASS);
        }
      }
    } else if (test->result() == TEST_TIMEOUT) {
      uint64_t time_ms = options_.deadline_threshold_ms();
      std::string timeout_str(test->name() + " killed because of timeout at " +
                              std::to_string(time_ms) + " ms.\n");
      test->AppendOutput(timeout_str);
    }

    if (test->ExpectFail()) {
      if (test->result() == TEST_FAIL) {
        // The test is expected to fail, it failed.
        test->set_result(TEST_XFAIL);
      } else if (test->result() == TEST_PASS) {
        // The test is expected to fail, it passed.
        test->set_result(TEST_XPASS);
      }
    }

    test->Print(options_.gtest_format());

    switch (test->result()) {
      case TEST_PASS:
        total_pass_tests_++;
        if (test->slow()) {
          total_slow_tests_++;
        }
        break;
      case TEST_XPASS:
        total_xpass_tests_++;
        break;
      case TEST_FAIL:
        total_fail_tests_++;
        break;
      case TEST_TIMEOUT:
        total_timeout_tests_++;
        break;
      case TEST_XFAIL:
        total_xfail_tests_++;
        break;
      case TEST_NONE:
        ERROR("Test result is TEST_NONE, this should not be possible.\n");
        exit(1);
    }
    finished_tests++;
    finished_.emplace(test->name(), std::move(*test));
    running_.erase(pid);
    running_by_name_.erase(test->name());
  }
  // The only valid error case is if ECHILD is returned because there are
  // no more processes left running.
  if (pid == -1 && errno != ECHILD) {
    ERROR("Unexpected failure from waitpid: %s\n", strerror(errno));
    exit(1);
  }
  return finished_tests;
}

void Isolate::CheckTestsTimeout() {
  for (auto& entry : running_) {
    Test* test = &entry.second;
    if (test->result() == TEST_TIMEOUT) {
      continue;
    }

    if (NanoTime() > test->start_ns() + deadline_threshold_ns_) {
      test->set_result(TEST_TIMEOUT);
      // Test gets cleaned up in CheckTestsFinished.
      kill(SIGKILL, entry.first);
    } else if (!test->slow() && NanoTime() > test->start_ns() + slow_threshold_ns_) {
      // Mark the test as running slow.
      test->set_slow(true);
    }
  }
}

void Isolate::HandleSignals() {
  if (g_signal == SIGINT) {
    for (auto& entry : running_) {
      kill(entry.first, SIGKILL);
    }
    exit(1);
  } else if (g_signal == SIGQUIT) {
    g_signal = 0;
    printf("List of current running tests:\n");
    // Make sure that the tests are always listed in the same order as
    // --gtest_list_tests order.
    for (auto& test_entry : tests_) {
      std::string test_name(GetTestName(test_entry));
      auto entry = running_by_name_.find(test_name);
      if (entry != running_by_name_.end()) {
        uint64_t run_time_ms = (NanoTime() - entry->second->start_ns()) / kNsPerMs;
        printf("  %s (%" PRId64 " ms)\n", entry->second->name().c_str(), run_time_ms);
      }
    }
  }
  g_signal = 0;
}

void Isolate::RunAllTests() {
  total_pass_tests_ = 0;
  total_xpass_tests_ = 0;
  total_fail_tests_ = 0;
  total_xfail_tests_ = 0;
  total_timeout_tests_ = 0;
  total_slow_tests_ = 0;
  running_.clear();
  finished_.clear();

  size_t finished = 0;
  size_t test_index = 0;
  while (finished < tests_.size()) {
    LaunchTests(&test_index);

    ReadTestsOutput();

    finished += CheckTestsFinished();

    CheckTestsTimeout();

    HandleSignals();

    // Sleep a bit before launching next set of processes.
    usleep(1000);
  }
}

void Isolate::PrintResults(size_t total, GTestColor color, const char* prefix, const char* title,
                           std::string* footer, bool (*match_func)(const Test&),
                           void (*print_func)(const Options&, const Test&)) {
  ColoredPrintf(color, prefix);
  printf(" %s, listed below:\n", BuildString(total, " test").c_str());
  for (auto& test_entry : tests_) {
    std::string name(GetTestName(test_entry));
    const Test& test = finished_.at(name);
    if (match_func(test)) {
      ColoredPrintf(color, prefix);
      printf(" %s", test.name().c_str());
      if (print_func) {
        print_func(options_, test);
      }
      printf("\n");
    }
  }
  if (total < 10) {
    *footer += ' ';
  }
  *footer += BuildString(total, (std::string(" ") + title + " TEST").c_str(), true) + '\n';
}

void Isolate::PrintFooter(uint64_t elapsed_time_ns) {
  ColoredPrintf(COLOR_GREEN, "[==========]");
  printf(" %s from %s ran. (%" PRId64 " ms total)\n", BuildString(total_tests_, " test").c_str(),
         BuildString(total_cases_, " test case").c_str(), elapsed_time_ns / kNsPerMs);

  ColoredPrintf(COLOR_GREEN, "[   PASS   ]");
  printf(" %s.", BuildString(total_pass_tests_, " test").c_str());
  size_t expected_fails = total_xfail_tests_ + total_xpass_tests_;
  if (expected_fails != 0) {
    printf(" (%s)", BuildString(expected_fails, " expected failure").c_str());
  }
  printf("\n");

  std::string footer;
  // Tests that ran slow.
  if (total_slow_tests_ != 0) {
    PrintResults(total_slow_tests_, COLOR_YELLOW, "[   SLOW   ]", "SLOW", &footer,
                 [](const Test& test) { return test.slow(); },
                 [](const Options& options, const Test& test) {
                   printf(" (%" PRIu64 " ms, exceeded %" PRIu64 " ms)", test.RunTimeNs() / kNsPerMs,
                          options.slow_threshold_ms());
                 });
  }

  // Tests that passed but should have failed.
  if (total_xpass_tests_ != 0) {
    PrintResults(total_xpass_tests_, COLOR_RED, "[  XPASS   ]", "SHOULD HAVE FAILED", &footer,
                 [](const Test& test) { return test.result() == TEST_XPASS; }, nullptr);
  }

  // Tests that timed out.
  if (total_timeout_tests_ != 0) {
    PrintResults(total_timeout_tests_, COLOR_RED, "[ TIMEOUT  ]", "TIMEOUT", &footer,
                 [](const Test& test) { return test.result() == TEST_TIMEOUT; },
                 [](const Options&, const Test& test) {
                   printf(" (stopped at %" PRIu64 " ms)", test.RunTimeNs() / kNsPerMs);
                 });
  }

  // Tests that failed.
  if (total_fail_tests_ != 0) {
    PrintResults(total_fail_tests_, COLOR_RED, "[   FAIL   ]", "FAILED", &footer,
                 [](const Test& test) { return test.result() == TEST_FAIL; }, nullptr);
  }

  if (!footer.empty()) {
    printf("\n%s", footer.c_str());
  }

  if (total_disable_tests_ != 0) {
    if (footer.empty()) {
      printf("\n");
    }
    ColoredPrintf(COLOR_YELLOW, "  YOU HAVE %s\n\n",
                  BuildString(total_disable_tests_, " DISABLED TEST", true).c_str());
  }

  fflush(stdout);
}

std::string XmlEscape(const std::string& xml) {
  std::string escaped;
  escaped.reserve(xml.size());

  for (auto c : xml) {
    switch (c) {
      case '<':
        escaped.append("&lt;");
        break;
      case '>':
        escaped.append("&gt;");
        break;
      case '&':
        escaped.append("&amp;");
        break;
      case '\'':
        escaped.append("&apos;");
        break;
      case '"':
        escaped.append("&quot;");
        break;
      default:
        escaped.append(1, c);
        break;
    }
  }

  return escaped;
}

class TestResultPrinter : public ::testing::EmptyTestEventListener {
 public:
  TestResultPrinter() : pinfo_(nullptr) {}
  virtual void OnTestStart(const ::testing::TestInfo& test_info) {
    pinfo_ = &test_info;  // Record test_info for use in OnTestPartResult.
  }
  virtual void OnTestPartResult(const ::testing::TestPartResult& result);

 private:
  const ::testing::TestInfo* pinfo_;
};

// Called after an assertion failure.
void TestResultPrinter::OnTestPartResult(const ::testing::TestPartResult& result) {
  // If the test part succeeded, we don't need to do anything.
  if (result.type() == ::testing::TestPartResult::kSuccess) {
    return;
  }

  // Print failure message from the assertion (e.g. expected this and got that).
  printf("%s:(%d) Failure in test %s.%s\n%s\n", result.file_name(), result.line_number(),
         pinfo_->test_case_name(), pinfo_->name(), result.message());
  fflush(stdout);
}

// Output xml file when --gtest_output is used, write this function as we can't reuse
// gtest.cc:XmlUnitTestResultPrinter. The reason is XmlUnitTestResultPrinter is totally
// defined in gtest.cc and not expose to outside. What's more, as we don't run gtest in
// the parent process, we don't have gtest classes which are needed by XmlUnitTestResultPrinter.
void Isolate::WriteXmlResults(uint64_t elapsed_time_ns, time_t start_time) {
  FILE* fp = fopen(options_.xml_file().c_str(), "w");
  if (fp == nullptr) {
    printf("Cannot open xml file '%s': %s\n", options_.xml_file().c_str(), strerror(errno));
    exit(1);
  }

  const tm* time_struct = localtime(&start_time);
  if (time_struct == nullptr) {
    ERROR("Unexpected failure from localtime: %s\n", strerror(errno));
    exit(1);
  }
  char timestamp[40];
  snprintf(timestamp, sizeof(timestamp), "%4d-%02d-%02dT%02d:%02d:%02d",
           time_struct->tm_year + 1900, time_struct->tm_mon + 1, time_struct->tm_mday,
           time_struct->tm_hour, time_struct->tm_min, time_struct->tm_sec);

  fputs("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n", fp);
  fprintf(fp, "<testsuites tests=\"%zu\" failures=\"%zu\" disabled=\"0\" errors=\"0\"",
          total_pass_tests_ + total_fail_tests_ + total_timeout_tests_ + total_xpass_tests_,
          total_fail_tests_ + total_timeout_tests_ + total_xpass_tests_);
  fprintf(fp, " timestamp=\"%s\" time=\"%.3lf\" name=\"AllTests\">\n", timestamp,
          double(elapsed_time_ns) / kNsPerMs);

  // Construct the cases information.
  struct CaseInfo {
    std::string case_name;
    size_t fails = 0;
    double elapsed_ms = 0;
    std::vector<const Test*> tests;
  };
  std::string last_case_name;
  std::vector<CaseInfo> cases;
  CaseInfo* info = nullptr;
  for (auto& test_entry : tests_) {
    std::string& case_name = std::get<0>(test_entry);
    std::string name(GetTestName(test_entry));
    const Test* test = &finished_.at(name);
    if (test->result() == TEST_XFAIL) {
      // Skip XFAIL tests.
      continue;
    }
    if (last_case_name != case_name) {
      CaseInfo case_info{.case_name = case_name.substr(0, case_name.size() - 1)};
      last_case_name = case_name;
      cases.push_back(case_info);
      info = &cases.back();
    }
    info->tests.push_back(test);
    info->elapsed_ms += double(test->RunTimeNs()) / kNsPerMs;
    if (test->result() != TEST_PASS) {
      info->fails++;
    }
  }

  for (auto& case_entry : cases) {
    fprintf(fp,
            "  <testsuite name=\"%s\" tests=\"%zu\" failures=\"%zu\" disabled=\"0\" errors=\"0\"",
            case_entry.case_name.c_str(), case_entry.tests.size(), case_entry.fails);
    fprintf(fp, " time=\"%.3lf\">\n", case_entry.elapsed_ms);

    for (auto test : case_entry.tests) {
      fprintf(fp, "    <testcase name=\"%s\" status=\"run\" time=\"%.3lf\" classname=\"%s\"",
              test->test_name().c_str(), double(test->RunTimeNs()) / kNsPerMs,
              case_entry.case_name.c_str());
      if (test->result() == TEST_PASS) {
        fputs(" />\n", fp);
      } else {
        fputs(">\n", fp);
        const std::string escaped_output = XmlEscape(test->output());
        fprintf(fp, "      <failure message=\"%s\" type=\"\">\n", escaped_output.c_str());
        fputs("      </failure>\n", fp);
        fputs("    </testcase>\n", fp);
      }
    }
    fputs("  </testsuite>\n", fp);
  }
  fputs("</testsuites>\n", fp);
  fclose(fp);
}

int Isolate::Run() {
  slow_threshold_ns_ = options_.slow_threshold_ms() * kNsPerMs;
  deadline_threshold_ns_ = options_.deadline_threshold_ms() * kNsPerMs;

  EnumerateTests();

  // Stop default result printer to avoid environment setup/teardown information for each test.
  ::testing::UnitTest::GetInstance()->listeners().Release(
      ::testing::UnitTest::GetInstance()->listeners().default_result_printer());
  ::testing::UnitTest::GetInstance()->listeners().Append(new TestResultPrinter);
  RegisterSignalHandler();

  std::string job_info("Running " + BuildString(total_tests_, " test") + " from " +
                       BuildString(total_cases_, " test case") + " (" +
                       BuildString(options_.job_count(), " job") + ").");

  int exit_code = 0;
  for (int i = 0; options_.num_iterations() < 0 || i < options_.num_iterations(); i++) {
    if (i > 0) {
      printf("\nRepeating all tests (iteration %d) . . .\n\n", i + 1);
    }
    ColoredPrintf(COLOR_GREEN, "[==========]");
    printf(" %s\n", job_info.c_str());
    fflush(stdout);

    time_t start_time = time(nullptr);
    uint64_t time_ns = NanoTime();
    RunAllTests();
    time_ns = NanoTime() - time_ns;

    PrintFooter(time_ns);

    if (!options_.xml_file().empty()) {
      WriteXmlResults(time_ns, start_time);
    }

    if (total_pass_tests_ + total_xfail_tests_ != tests_.size()) {
      exit_code = 1;
    }
  }

  return exit_code;
}
