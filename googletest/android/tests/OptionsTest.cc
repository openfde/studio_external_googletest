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
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "Options.h"

class Capture {
 public:
  Capture() = default;
  ~Capture() {
    if (stdout_fd_ != -1) {
      Stop();
    }
  }

  void Start() {
    fflush(stdout);
    ASSERT_EQ(-1, stdout_fd_);
    stdout_fd_ = dup(STDOUT_FILENO);
    ASSERT_NE(-1, stdout_fd_);
    int fds[2];
    ASSERT_NE(-1, pipe(fds));
    fd_ = fds[0];
    close(STDOUT_FILENO);
    ASSERT_NE(-1, dup2(fds[1], STDOUT_FILENO));
    close(fds[1]);

    stdout = fdopen(STDOUT_FILENO, "a");
    if (stdout == nullptr) {
      fprintf(stderr, "Failed to open stdout: %s\n", strerror(errno));
      exit(1);
    }
  }

  void Stop() {
    fflush(stdout);
    ASSERT_NE(-1, stdout_fd_);
    output_ = "";
    close(STDOUT_FILENO);
    // Read all of the data from
    std::vector<char> buffer(4096);
    while (true) {
      ssize_t bytes = read(fd_, buffer.data(), buffer.size() - 1);
      ASSERT_NE(-1, bytes);
      if (bytes == 0) {
        break;
      }
      buffer[bytes] = '\0';
      output_ += buffer.data();
    }
    close(fd_);
    fd_ = -1;
    ASSERT_NE(-1, dup2(stdout_fd_, STDOUT_FILENO));
    stdout = fdopen(STDOUT_FILENO, "a");
    if (stdout == nullptr) {
      fprintf(stderr, "Failed to open stdout: %s\n", strerror(errno));
      exit(1);
    }
    close(stdout_fd_);
    stdout_fd_ = -1;
  }

  const std::string& output() { return output_; }

 private:
  int stdout_fd_ = -1;
  int fd_ = -1;

  std::string output_;
};

TEST(OptionsTest, unknown_arg) {
  Capture capture;
  capture.Start();
  std::vector<const char*> cur_args{"ignore", "--unknown_arg"};
  std::vector<const char*> child_args;
  Options options;
  bool parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  ASSERT_FALSE(parsed) << "Process did not fail properly.";
  ASSERT_EQ("Unknown argument: --unknown_arg\n", capture.output());
}

TEST(OptionsTest, unknown_arg_single_dash) {
  Capture capture;
  capture.Start();
  std::vector<const char*> cur_args{"ignore", "-unknown_arg"};
  std::vector<const char*> child_args;
  Options options;
  bool parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  ASSERT_FALSE(parsed) << "Process did not fail properly.";
  ASSERT_EQ("Unknown argument: -unknown_arg\n", capture.output());
}

TEST(OptionsTest, extra_arg) {
  Capture capture;
  capture.Start();
  std::vector<const char*> cur_args{"ignore", "extra"};
  std::vector<const char*> child_args;
  Options options;
  bool parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  ASSERT_FALSE(parsed) << "Process did not fail properly.";
  ASSERT_EQ("Unexpected argument 'extra'\n", capture.output());
}

TEST(OptionsTest, check_defaults) {
  std::vector<const char*> cur_args{"ignore"};
  std::vector<const char*> child_args;
  Options options;
  ASSERT_TRUE(options.Process(cur_args, &child_args));
  EXPECT_LT(0U, options.job_count());
  EXPECT_EQ(90000ULL, options.deadline_threshold_ms());
  EXPECT_EQ(2000ULL, options.slow_threshold_ms());
  EXPECT_EQ("auto", options.color());
  EXPECT_EQ("", options.xml_file());
  EXPECT_EQ("", options.filter());
  EXPECT_EQ(1, options.num_iterations());
  EXPECT_TRUE(options.print_time());
  EXPECT_FALSE(options.gtest_format());
  EXPECT_FALSE(options.allow_disabled_tests());
  EXPECT_FALSE(options.list_tests());
  EXPECT_EQ(std::vector<const char*>{"ignore"}, child_args);
}

TEST(OptionsTest, gtest_format) {
  std::vector<const char*> cur_args{"ignore", "--gtest_format"};
  std::vector<const char*> child_args;
  Options options;
  ASSERT_TRUE(options.Process(cur_args, &child_args));
  EXPECT_TRUE(options.gtest_format());
  EXPECT_EQ(std::vector<const char*>{"ignore"}, child_args);
}

TEST(OptionsTest, gtest_format_error_argument) {
  Capture capture;
  capture.Start();
  std::vector<const char*> cur_args{"ignore", "--gtest_format=not_allowed"};
  std::vector<const char*> child_args;
  Options options;
  bool parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  ASSERT_FALSE(parsed) << "Process did not fail properly.";
  ASSERT_EQ("--gtest_format does not take an argument.\n", capture.output());
}

TEST(OptionsTest, gtest_list_tests) {
  std::vector<const char*> cur_args{"ignore", "--gtest_list_tests"};
  std::vector<const char*> child_args;
  Options options;
  ASSERT_TRUE(options.Process(cur_args, &child_args));
  EXPECT_TRUE(options.list_tests());
  EXPECT_EQ(std::vector<const char*>{"ignore"}, child_args);
}

TEST(OptionsTest, gtest_list_tests_error_argument) {
  Capture capture;
  capture.Start();
  std::vector<const char*> cur_args{"ignore", "--gtest_list_tests=nothing"};
  std::vector<const char*> child_args;
  Options options;
  bool parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  ASSERT_FALSE(parsed) << "Process did not fail properly.";
  ASSERT_EQ("--gtest_list_tests does not take an argument.\n", capture.output());
}

TEST(OptionsTest, job_count_single_arg) {
  std::vector<const char*> cur_args{"ignore", "-j11"};
  std::vector<const char*> child_args;
  Options options;
  ASSERT_TRUE(options.Process(cur_args, &child_args));
  EXPECT_EQ(11U, options.job_count());
  EXPECT_EQ(std::vector<const char*>{"ignore"}, child_args);
}

TEST(OptionsTest, job_count_second_arg) {
  std::vector<const char*> cur_args{"ignore", "-j", "23"};
  std::vector<const char*> child_args;
  Options options;
  ASSERT_TRUE(options.Process(cur_args, &child_args));
  EXPECT_EQ(23U, options.job_count());
  EXPECT_EQ(std::vector<const char*>{"ignore"}, child_args);
}

TEST(OptionsTest, job_count_error_single_arg) {
  Capture capture;
  capture.Start();
  std::vector<const char*> cur_args{"ignore", "-j0bad"};
  std::vector<const char*> child_args;
  Options options;
  bool parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  ASSERT_FALSE(parsed) << "Process did not fail properly.";
  ASSERT_EQ("-j value is not formatted as a numeric value (0bad)\n", capture.output());
}

TEST(OptionsTest, job_count_error_second_arg) {
  Capture capture;
  capture.Start();
  std::vector<const char*> cur_args{"ignore", "-j", "34b"};
  std::vector<const char*> child_args;
  Options options;
  bool parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  ASSERT_FALSE(parsed) << "Process did not fail properly.";
  ASSERT_EQ("-j value is not formatted as a numeric value (34b)\n", capture.output());
}

TEST(OptionsTest, job_count_error_no_arg) {
  Capture capture;
  capture.Start();
  std::vector<const char*> cur_args{"ignore", "-j"};
  std::vector<const char*> child_args;
  Options options;
  bool parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  ASSERT_FALSE(parsed) << "Process did not fail properly.";
  ASSERT_EQ("-j requires an argument.\n", capture.output());
}

TEST(OptionsTest, deadline_threshold_ms) {
  std::vector<const char*> cur_args{"ignore", "--deadline_threshold_ms=3200"};
  std::vector<const char*> child_args;
  Options options;
  ASSERT_TRUE(options.Process(cur_args, &child_args));
  EXPECT_EQ(3200ULL, options.deadline_threshold_ms());
  EXPECT_EQ(std::vector<const char*>{"ignore"}, child_args);
}

TEST(OptionsTest, deadline_threshold_ms_error_no_value) {
  Capture capture;
  capture.Start();
  std::vector<const char*> cur_args{"ignore", "--deadline_threshold_ms"};
  std::vector<const char*> child_args;
  Options options;
  bool parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  ASSERT_FALSE(parsed) << "Process did not fail properly.";
  ASSERT_EQ("--deadline_threshold_ms requires an argument.\n", capture.output());
}

TEST(OptionsTest, deadline_threshold_ms_error_not_a_number) {
  Capture capture;
  capture.Start();
  std::vector<const char*> cur_args{"ignore", "--deadline_threshold_ms=bad"};
  std::vector<const char*> child_args;
  Options options;
  bool parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  ASSERT_FALSE(parsed) << "Process did not fail properly.";
  ASSERT_EQ("--deadline_threshold_ms value is not formatted as a numeric value (bad)\n",
            capture.output());
}

TEST(OptionsTest, deadline_threshold_ms_error_illegal_value) {
  Capture capture;
  capture.Start();
  std::vector<const char*> cur_args{"ignore", "--deadline_threshold_ms=0"};
  std::vector<const char*> child_args;
  Options options;
  bool parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  ASSERT_FALSE(parsed) << "Process did not fail properly.";
  ASSERT_EQ("--deadline_threshold_ms requires a number greater than zero.\n", capture.output());
}

TEST(OptionsTest, slow_threshold_ms) {
  std::vector<const char*> cur_args{"ignore", "--slow_threshold_ms=4580"};
  std::vector<const char*> child_args;
  Options options;
  ASSERT_TRUE(options.Process(cur_args, &child_args));
  EXPECT_EQ(4580ULL, options.slow_threshold_ms());
  EXPECT_EQ(std::vector<const char*>{"ignore"}, child_args);
}

TEST(OptionsTest, slow_threshold_ms_error_no_value) {
  Capture capture;
  capture.Start();
  std::vector<const char*> cur_args{"ignore", "--slow_threshold_ms"};
  std::vector<const char*> child_args;
  Options options;
  bool parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  ASSERT_FALSE(parsed) << "Process did not fail properly.";
  ASSERT_EQ("--slow_threshold_ms requires an argument.\n", capture.output());
}

TEST(OptionsTest, slow_threshold_ms_error_not_a_number) {
  Capture capture;
  capture.Start();
  Options options;
  std::vector<const char*> cur_args{"ignore", "--slow_threshold_ms=not"};
  std::vector<const char*> child_args;
  bool parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  ASSERT_FALSE(parsed) << "Process did not fail properly.";
  ASSERT_EQ("--slow_threshold_ms value is not formatted as a numeric value (not)\n",
            capture.output());
}

TEST(OptionsTest, slow_threshold_ms_error_illegal_value) {
  Capture capture;
  capture.Start();
  std::vector<const char*> cur_args{"ignore", "--slow_threshold_ms=0"};
  std::vector<const char*> child_args;
  Options options;
  bool parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  ASSERT_FALSE(parsed) << "Process did not fail properly.";
  ASSERT_EQ("--slow_threshold_ms requires a number greater than zero.\n", capture.output());
}

TEST(OptionsTest, gtest_color) {
  std::vector<const char*> cur_args{"ignore", "--gtest_color=yes"};
  std::vector<const char*> child_args;
  Options options;
  ASSERT_TRUE(options.Process(cur_args, &child_args));
  EXPECT_EQ("yes", options.color());
  EXPECT_EQ((std::vector<const char*>{"ignore", "--gtest_color=yes"}), child_args);
}

TEST(OptionsTest, gtest_color_error_no_value) {
  Capture capture;
  capture.Start();
  std::vector<const char*> cur_args{"ignore", "--gtest_color="};
  std::vector<const char*> child_args;
  Options options;
  bool parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  ASSERT_FALSE(parsed) << "Process did not fail properly.";
  ASSERT_EQ("--gtest_color requires an argument.\n", capture.output());
}

TEST(OptionsTest, gtest_filter) {
  std::vector<const char*> cur_args{"ignore", "--gtest_filter=filter"};
  std::vector<const char*> child_args;
  Options options;
  ASSERT_TRUE(options.Process(cur_args, &child_args));
  EXPECT_EQ("filter", options.filter());
  EXPECT_EQ(std::vector<const char*>{"ignore"}, child_args);
}

TEST(OptionsTest, gtest_filter_error_no_value) {
  Capture capture;
  capture.Start();
  std::vector<const char*> cur_args{"ignore", "--gtest_filter"};
  std::vector<const char*> child_args;
  Options options;
  bool parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  ASSERT_FALSE(parsed) << "Process did not fail properly.";
  ASSERT_EQ("--gtest_filter requires an argument.\n", capture.output());
}

TEST(OptionsTest, gtest_also_run_disabled_tests) {
  std::vector<const char*> cur_args{"ignore", "--gtest_also_run_disabled_tests"};
  std::vector<const char*> child_args;
  Options options;
  ASSERT_TRUE(options.Process(cur_args, &child_args));
  EXPECT_TRUE(options.allow_disabled_tests());
  EXPECT_EQ((std::vector<const char*>{"ignore", "--gtest_also_run_disabled_tests"}), child_args);
}

TEST(OptionsTest, gtest_also_run_disabled_tests_error_argument) {
  Capture capture;
  capture.Start();
  std::vector<const char*> cur_args{"ignore", "--gtest_also_run_disabled_tests=nothing"};
  std::vector<const char*> child_args;
  Options options;
  bool parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  ASSERT_FALSE(parsed) << "Process did not fail properly.";
  ASSERT_EQ("--gtest_also_run_disabled_tests does not take an argument.\n", capture.output());
}

TEST(OptionsTest, gtest_repeat) {
  std::vector<const char*> cur_args{"ignore", "--gtest_repeat=10"};
  std::vector<const char*> child_args;
  Options options;
  ASSERT_TRUE(options.Process(cur_args, &child_args));
  EXPECT_EQ(10, options.num_iterations());
  EXPECT_EQ(std::vector<const char*>{"ignore"}, child_args);

  cur_args.clear();
  cur_args.push_back("ignore");
  cur_args.push_back("--gtest_repeat=-1");
  ASSERT_TRUE(options.Process(cur_args, &child_args));
  EXPECT_EQ(-1, options.num_iterations());
  EXPECT_EQ(std::vector<const char*>{"ignore"}, child_args);
}

TEST(OptionsTest, gtest_repeat_error_no_value) {
  Capture capture;
  capture.Start();
  std::vector<const char*> cur_args{"ignore", "--gtest_repeat"};
  std::vector<const char*> child_args;
  Options options;
  bool parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  ASSERT_FALSE(parsed) << "Process did not fail properly.";
  ASSERT_EQ("--gtest_repeat requires an argument.\n", capture.output());
}

TEST(OptionsTest, gtest_repeat_error_overflow) {
  Capture capture;
  capture.Start();
  std::vector<const char*> cur_args{"ignore", "--gtest_repeat=2147483747"};
  std::vector<const char*> child_args;
  Options options;
  bool parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  ASSERT_FALSE(parsed) << "Process did not fail properly.";
  ASSERT_EQ("--gtest_repeat has a value that overflows (2147483747)\n", capture.output());

  cur_args.clear();
  cur_args.push_back("ignore");
  cur_args.push_back("--gtest_repeat=-2147483747");
  capture.Start();
  parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  ASSERT_FALSE(parsed) << "Process did not fail properly.";
  ASSERT_EQ("--gtest_repeat has a value that overflows (-2147483747)\n", capture.output());
}

TEST(OptionsTest, gtest_print_time) {
  std::vector<const char*> cur_args{"ignore", "--gtest_print_time=0"};
  std::vector<const char*> child_args;
  Options options;
  ASSERT_TRUE(options.Process(cur_args, &child_args));
  EXPECT_FALSE(options.print_time());
  EXPECT_EQ(std::vector<const char*>{"ignore"}, child_args);

  cur_args.clear();
  cur_args.push_back("ignore");
  cur_args.push_back("--gtest_print_time=1");
  ASSERT_TRUE(options.Process(cur_args, &child_args));
  EXPECT_TRUE(options.print_time());
  EXPECT_EQ(std::vector<const char*>{"ignore"}, child_args);
}

TEST(OptionsTest, gtest_output) {
  std::vector<const char*> cur_args{"ignore", "--gtest_output=xml:/file.xml"};
  std::vector<const char*> child_args;
  Options options;
  ASSERT_TRUE(options.Process(cur_args, &child_args));
  EXPECT_EQ("/file.xml", options.xml_file());
  EXPECT_EQ(std::vector<const char*>{"ignore"}, child_args);

  cur_args.clear();
  cur_args.push_back("ignore");
  cur_args.push_back("--gtest_output=xml:/directory/");
  ASSERT_TRUE(options.Process(cur_args, &child_args));
  EXPECT_EQ("/directory/test_details.xml", options.xml_file());
  EXPECT_EQ(std::vector<const char*>{"ignore"}, child_args);

  cur_args.clear();
  cur_args.push_back("ignore");
  cur_args.push_back("--gtest_output=xml:cwd.xml");
  ASSERT_TRUE(options.Process(cur_args, &child_args));
  char* cwd = getcwd(nullptr, 0);
  std::string expected_file(cwd);
  expected_file += "/cwd.xml";
  free(cwd);
  EXPECT_EQ(expected_file, options.xml_file());
  EXPECT_EQ(std::vector<const char*>{"ignore"}, child_args);
}

TEST(OptionsTest, gtest_output_error_no_value) {
  Capture capture;
  capture.Start();
  std::vector<const char*> cur_args{"ignore", "--gtest_output"};
  std::vector<const char*> child_args;
  Options options;
  bool parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  ASSERT_FALSE(parsed) << "Process did not fail properly.";
  ASSERT_EQ("--gtest_output requires an argument.\n", capture.output());
}

TEST(OptionsTest, gtest_output_error_no_xml) {
  Capture capture;
  capture.Start();
  std::vector<const char*> cur_args{"ignore", "--gtest_output=xml:"};
  std::vector<const char*> child_args;
  Options options;
  bool parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  ASSERT_FALSE(parsed) << "Process did not fail properly.";
  ASSERT_EQ("--gtest_output requires a file name after xml:\n", capture.output());

  cur_args.clear();
  cur_args.push_back("ignore");
  cur_args.push_back("--gtest_output=not_xml");
  capture.Start();
  parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  ASSERT_FALSE(parsed) << "Process did not fail properly.";
  ASSERT_EQ("--gtest_output only supports an xml output file.\n", capture.output());
}

TEST(OptionsTest, gtest_death_test_style) {
  std::vector<const char*> cur_args{"ignore", "--gtest_death_test_style=something"};
  std::vector<const char*> child_args;
  Options options;
  ASSERT_TRUE(options.Process(cur_args, &child_args));
  EXPECT_EQ((std::vector<const char*>{"ignore", "--gtest_death_test_style=something"}), child_args);
}

TEST(OptionsTest, gtest_death_test_style_error_no_value) {
  Capture capture;
  capture.Start();
  std::vector<const char*> cur_args{"ignore", "--gtest_death_test_style"};
  std::vector<const char*> child_args;
  Options options;
  bool parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  ASSERT_FALSE(parsed) << "Process did not fail properly.";
  ASSERT_EQ("--gtest_death_test_style requires an argument.\n", capture.output());
}

static void CheckIncompatible(const std::string arg) {
  Capture capture;
  capture.Start();
  std::vector<const char*> cur_args{"ignore", arg.c_str()};
  std::vector<const char*> child_args;
  Options options;
  bool parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  ASSERT_FALSE(parsed) << "Process did not fail properly for arg " + arg;
  ASSERT_EQ(arg + " is not compatible with isolation runs.\n", capture.output());

  cur_args.clear();
  cur_args.push_back("ignore");
  cur_args.push_back(arg.c_str());
  capture.Start();
  parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  ASSERT_FALSE(parsed) << "Process did not fail properly for arg " + arg;
  ASSERT_EQ(arg + " is not compatible with isolation runs.\n", capture.output());
}

TEST(OptionsTest, incompatible) {
  CheckIncompatible("--gtest_break_on_failure");
  CheckIncompatible("--gtest_catch_exceptions");
  CheckIncompatible("--gtest_random_seed");
  CheckIncompatible("--gtest_shuffle");
  CheckIncompatible("--gtest_stream_result_to");
  CheckIncompatible("--gtest_throw_on_failure");
}

TEST(OptionsTest, verify_non_env_variables) {
  EXPECT_NE(-1, setenv("DEADLINE_THRESHOLD_MS", "VALUE", 1));
  EXPECT_NE(-1, setenv("SLOW_THRESHOLD_MS", "VALUE", 1));
  EXPECT_NE(-1, setenv("GTEST_FORMAT", "VALUE", 1));
  EXPECT_NE(-1, setenv("GTEST_LIST_TESTS", "VALUE", 1));

  std::vector<const char*> cur_args{"ignore"};
  std::vector<const char*> child_args;
  Options options;
  EXPECT_TRUE(options.Process(cur_args, &child_args));
  EXPECT_LT(0U, options.job_count());
  EXPECT_EQ(90000ULL, options.deadline_threshold_ms());
  EXPECT_EQ(2000ULL, options.slow_threshold_ms());
  EXPECT_EQ("auto", options.color());
  EXPECT_EQ("", options.xml_file());
  EXPECT_EQ("", options.filter());
  EXPECT_EQ(1, options.num_iterations());
  EXPECT_TRUE(options.print_time());
  EXPECT_FALSE(options.gtest_format());
  EXPECT_FALSE(options.allow_disabled_tests());
  EXPECT_FALSE(options.list_tests());
  EXPECT_EQ(std::vector<const char*>{"ignore"}, child_args);

  EXPECT_NE(-1, unsetenv("DEADLINE_THRESHOLD_MS"));
  EXPECT_NE(-1, unsetenv("SLOW_THRESHOLD_MS"));
  EXPECT_NE(-1, unsetenv("GTEST_FORMAT"));
  EXPECT_NE(-1, unsetenv("GTEST_LIST_TESTS"));
}

TEST(OptionsTest, gtest_filter_from_env) {
  ASSERT_NE(-1, setenv("GTEST_FILTER", "filter_value", 1));

  std::vector<const char*> cur_args{"ignore"};
  std::vector<const char*> child_args;
  Options options;
  EXPECT_TRUE(options.Process(cur_args, &child_args));
  EXPECT_EQ("filter_value", options.filter());
  EXPECT_EQ(std::vector<const char*>{"ignore"}, child_args);

  ASSERT_NE(-1, unsetenv("GTEST_FILTER"));
}

TEST(OptionsTest, gtest_filter_error_no_value_from_env) {
  ASSERT_NE(-1, setenv("GTEST_FILTER", "", 1));

  Capture capture;
  capture.Start();
  std::vector<const char*> cur_args{"ignore"};
  std::vector<const char*> child_args;
  Options options;
  bool parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  EXPECT_FALSE(parsed) << "Process did not fail properly.";
  EXPECT_EQ("env[GTEST_FILTER] requires an argument.\n", capture.output());

  ASSERT_NE(-1, unsetenv("GTEST_FILTER"));
}

TEST(OptionsTest, gtest_also_run_disabled_tests_from_env) {
  ASSERT_NE(-1, setenv("GTEST_ALSO_RUN_DISABLED_TESTS", "", 1));

  std::vector<const char*> cur_args{"ignore"};
  std::vector<const char*> child_args;
  Options options;
  EXPECT_TRUE(options.Process(cur_args, &child_args));
  EXPECT_TRUE(options.allow_disabled_tests());
  EXPECT_EQ(std::vector<const char*>{"ignore"}, child_args);

  ASSERT_NE(-1, unsetenv("GTEST_ALSO_RUN_DISABLED_TESTS"));
}

TEST(OptionsTest, gtest_also_run_disabled_tests_error_argument_from_env) {
  ASSERT_NE(-1, setenv("GTEST_ALSO_RUN_DISABLED_TESTS", "one", 1));

  Capture capture;
  capture.Start();
  std::vector<const char*> cur_args{"ignore"};
  std::vector<const char*> child_args;
  Options options;
  bool parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  EXPECT_FALSE(parsed) << "Process did not fail properly.";
  EXPECT_EQ("env[GTEST_ALSO_RUN_DISABLED_TESTS] does not take an argument.\n", capture.output());

  ASSERT_NE(-1, unsetenv("GTEST_ALSO_RUN_DISABLED_TESTS"));
}

TEST(OptionsTest, gtest_repeat_from_env) {
  ASSERT_NE(-1, setenv("GTEST_REPEAT", "34", 1));

  std::vector<const char*> cur_args{"ignore"};
  std::vector<const char*> child_args;
  Options options;
  EXPECT_TRUE(options.Process(cur_args, &child_args));
  EXPECT_EQ(34, options.num_iterations());
  EXPECT_EQ(std::vector<const char*>{"ignore"}, child_args);

  ASSERT_NE(-1, unsetenv("GTEST_REPEAT"));
}

TEST(OptionsTest, gtest_repeat_error_no_value_from_env) {
  ASSERT_NE(-1, setenv("GTEST_REPEAT", "", 1));

  Capture capture;
  capture.Start();
  std::vector<const char*> cur_args{"ignore"};
  std::vector<const char*> child_args;
  Options options;
  bool parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  EXPECT_FALSE(parsed) << "Process did not fail properly.";
  EXPECT_EQ("env[GTEST_REPEAT] requires an argument.\n", capture.output());

  ASSERT_NE(-1, unsetenv("GTEST_REPEAT"));
}

TEST(OptionsTest, gtest_repeat_error_overflow_from_env) {
  ASSERT_NE(-1, setenv("GTEST_REPEAT", "2147483747", 1));

  Capture capture;
  capture.Start();
  std::vector<const char*> cur_args{"ignore"};
  std::vector<const char*> child_args;
  Options options;
  bool parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  EXPECT_FALSE(parsed) << "Process did not fail properly.";
  EXPECT_EQ("env[GTEST_REPEAT] has a value that overflows (2147483747)\n", capture.output());

  ASSERT_NE(-1, setenv("GTEST_REPEAT", "-2147483747", 1));

  capture.Start();
  parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  ASSERT_FALSE(parsed) << "Process did not fail properly.";
  ASSERT_EQ("env[GTEST_REPEAT] has a value that overflows (-2147483747)\n", capture.output());

  ASSERT_NE(-1, unsetenv("GTEST_REPEAT"));
}

TEST(OptionsTest, gtest_color_from_env) {
  ASSERT_NE(-1, setenv("GTEST_COLOR", "yes", 1));

  std::vector<const char*> cur_args{"ignore"};
  std::vector<const char*> child_args;
  Options options;
  EXPECT_TRUE(options.Process(cur_args, &child_args));
  EXPECT_EQ("yes", options.color());
  EXPECT_EQ(std::vector<const char*>{"ignore"}, child_args);

  ASSERT_NE(-1, unsetenv("GTEST_COLOR"));
}

TEST(OptionsTest, gtest_color_error_no_value_from_env) {
  ASSERT_NE(-1, setenv("GTEST_COLOR", "", 1));

  Capture capture;
  capture.Start();
  std::vector<const char*> cur_args{"ignore"};
  std::vector<const char*> child_args;
  Options options;
  bool parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  EXPECT_FALSE(parsed) << "Process did not fail properly.";
  EXPECT_EQ("env[GTEST_COLOR] requires an argument.\n", capture.output());

  ASSERT_NE(-1, unsetenv("GTEST_COLOR"));
}

TEST(OptionsTest, gtest_print_time_from_env) {
  ASSERT_NE(-1, setenv("GTEST_PRINT_TIME", "0", 1));

  std::vector<const char*> cur_args{"ignore"};
  std::vector<const char*> child_args;
  Options options;
  EXPECT_TRUE(options.Process(cur_args, &child_args));
  EXPECT_FALSE(options.print_time());
  EXPECT_EQ(std::vector<const char*>{"ignore"}, child_args);

  ASSERT_NE(-1, unsetenv("GTEST_PRINT_TIME"));
}

TEST(OptionsTest, gtest_output_from_env) {
  ASSERT_NE(-1, setenv("GTEST_OUTPUT", "xml:/file.xml", 1));

  std::vector<const char*> cur_args{"ignore"};
  std::vector<const char*> child_args;
  Options options;
  EXPECT_TRUE(options.Process(cur_args, &child_args));
  EXPECT_EQ("/file.xml", options.xml_file());
  EXPECT_EQ(std::vector<const char*>{"ignore"}, child_args);

  ASSERT_NE(-1, unsetenv("GTEST_PRINT_TIME"));
}

TEST(OptionsTest, gtest_output_error_no_value_from_env) {
  ASSERT_NE(-1, setenv("GTEST_OUTPUT", "", 1));

  Capture capture;
  capture.Start();
  std::vector<const char*> cur_args{"ignore"};
  std::vector<const char*> child_args;
  Options options;
  bool parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  EXPECT_FALSE(parsed) << "Process did not fail properly.";
  EXPECT_EQ("env[GTEST_OUTPUT] requires an argument.\n", capture.output());

  ASSERT_NE(-1, unsetenv("GTEST_OUTPUT"));
}

TEST(OptionsTest, gtest_output_error_no_xml_from_env) {
  ASSERT_NE(-1, setenv("GTEST_OUTPUT", "xml:", 1));

  Capture capture;
  capture.Start();
  std::vector<const char*> cur_args{"ignore"};
  std::vector<const char*> child_args;
  Options options;
  bool parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  EXPECT_FALSE(parsed) << "Process did not fail properly.";
  EXPECT_EQ("env[GTEST_OUTPUT] requires a file name after xml:\n", capture.output());

  ASSERT_NE(-1, setenv("GTEST_OUTPUT", "not_xml", 1));

  capture.Start();
  parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  EXPECT_FALSE(parsed) << "Process did not fail properly.";
  EXPECT_EQ("env[GTEST_OUTPUT] only supports an xml output file.\n", capture.output());

  ASSERT_NE(-1, unsetenv("GTEST_OUTPUT"));
}

TEST(OptionsTest, gtest_death_test_style_from_env) {
  ASSERT_NE(-1, setenv("GTEST_DEATH_TEST_STYLE", "fast", 1));

  std::vector<const char*> cur_args{"ignore"};
  std::vector<const char*> child_args;
  Options options;
  EXPECT_TRUE(options.Process(cur_args, &child_args));
  EXPECT_EQ(std::vector<const char*>{"ignore"}, child_args);

  ASSERT_NE(-1, unsetenv("GTEST_DEATH_TEST_STYLE"));
}

TEST(OptionsTest, gtest_death_test_style_error_no_value_from_env) {
  ASSERT_NE(-1, setenv("GTEST_DEATH_TEST_STYLE", "", 1));

  Capture capture;
  capture.Start();
  std::vector<const char*> cur_args{"ignore"};
  std::vector<const char*> child_args;
  Options options;
  bool parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  EXPECT_FALSE(parsed) << "Process did not fail properly.";
  EXPECT_EQ("env[GTEST_DEATH_TEST_STYLE] requires an argument.\n", capture.output());

  ASSERT_NE(-1, unsetenv("GTEST_DEATH_TEST_STYLE"));
}

static void CheckIncompatibleFromEnv(const std::string env_var) {
  ASSERT_NE(-1, setenv(env_var.c_str(), "", 1));

  Capture capture;
  capture.Start();
  std::vector<const char*> cur_args{"ignore"};
  std::vector<const char*> child_args;
  Options options;
  bool parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  EXPECT_FALSE(parsed) << "Process did not fail properly for env var " + env_var;
  EXPECT_EQ("env[" + env_var + "] is not compatible with isolation runs.\n", capture.output());

  ASSERT_NE(-1, setenv(env_var.c_str(), "not_empty", 1));

  capture.Start();
  parsed = options.Process(cur_args, &child_args);
  capture.Stop();
  EXPECT_FALSE(parsed) << "Process did not fail properly for env var " + env_var;
  EXPECT_EQ("env[" + env_var + "] is not compatible with isolation runs.\n", capture.output());

  ASSERT_NE(-1, unsetenv(env_var.c_str()));
}

TEST(OptionsTest, incompatible_from_env) {
  CheckIncompatibleFromEnv("GTEST_BREAK_ON_FAILURE");
  CheckIncompatibleFromEnv("GTEST_CATCH_EXCEPTIONS");
  CheckIncompatibleFromEnv("GTEST_RANDOM_SEED");
  CheckIncompatibleFromEnv("GTEST_SHUFFLE");
  CheckIncompatibleFromEnv("GTEST_STREAM_RESULT_TO");
  CheckIncompatibleFromEnv("GTEST_THROW_ON_FAILURE");
}
