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

#ifndef GTEST_ANDROID_ISOLATE_H_
#define GTEST_ANDROID_ISOLATE_H_

#include <stdint.h>

#include <string>
#include <tuple>
#include <unordered_map>
#include <vector>

#include "Color.h"
#include "Options.h"
#include "Test.h"

class Isolate {
 public:
  Isolate(const Options& options, const std::vector<const char*>& child_args)
      : options_(options), child_args_(child_args) {}

  int Run();

  void EnumerateTests();

  void LaunchTests(size_t* test_index);

  void ReadTestsOutput();

  size_t CheckTestsFinished();

  void CheckTestsTimeout();

  void HandleSignals();

  void RunAllTests();

  void WriteXmlResults(uint64_t elapsed_time_ns, time_t start_time);

  void PrintResults(size_t total, GTestColor color, const char* prefix, const char* title,
                    std::string* footer, bool (*match_func)(const Test&),
                    void (*print_func)(const Options&, const Test&));

  void PrintFooter(uint64_t elapsed_time_ns);

  void ChildProcessFn(const std::tuple<std::string, std::string>& test);

  static std::string GetTestName(const std::tuple<std::string, std::string>& test) {
    return std::get<0>(test) + std::get<1>(test);
  }

 private:
  const Options& options_;
  const std::vector<const char*>& child_args_;

  size_t total_cases_ = 0;
  size_t total_tests_ = 0;
  size_t total_disable_tests_ = 0;
  size_t total_pass_tests_;
  size_t total_xpass_tests_;
  size_t total_fail_tests_;
  size_t total_xfail_tests_;
  size_t total_timeout_tests_;
  size_t total_slow_tests_;

  uint64_t slow_threshold_ns_;
  uint64_t deadline_threshold_ns_;
  std::vector<std::tuple<std::string, std::string>> tests_;

  std::unordered_map<pid_t, Test> running_;
  std::unordered_map<std::string, const Test*> running_by_name_;
  std::unordered_map<std::string, Test> finished_;
};

#endif  // GTEST_ANDROID_ISOLATE_H_
