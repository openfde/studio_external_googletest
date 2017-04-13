/*
 * Copyright (C) 2014 The Android Open Source Project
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

#include <inttypes.h>
#include <stdio.h>
#include <unistd.h>

#include <string>
#include <tuple>
#include <vector>

#include <gtest/gtest.h>

#include "Color.h"
#include "Log.h"
#include "NanoTime.h"
#include "Test.h"

Test::Test(std::tuple<std::string, std::string>& test, int fd)
    : case_name_(std::get<0>(test)),
      test_name_(std::get<1>(test)),
      name_(case_name_ + test_name_),
      fd_(fd),
      start_ns_(NanoTime()) {}

void Test::Stop() {
  end_ns_ = NanoTime();
}

void Test::CloseFd() {
  close(fd_);
  fd_ = -1;
}

void Test::PrintGtestFormat() {
  ColoredPrintf(COLOR_GREEN, "[ RUN      ]");
  printf(" %s\n", name_.c_str());
  printf("%s", output_.c_str());

  switch (result_) {
    case TEST_PASS:
    case TEST_XFAIL:
      ColoredPrintf(COLOR_GREEN, "[       OK ]");
      break;
    default:
      ColoredPrintf(COLOR_RED, "[  FAILED  ]");
      break;
  }
  printf(" %s", name_.c_str());
  if (::testing::GTEST_FLAG(print_time)) {
    printf(" (%" PRId64 " ms)", RunTimeNs() / kNsPerMs);
  }
  printf("\n");
  fflush(stdout);
}

void Test::Print(bool gtest_format) {
  if (gtest_format) {
    PrintGtestFormat();
    return;
  }

  switch (result_) {
    case TEST_PASS:
      ColoredPrintf(COLOR_GREEN, "[    OK    ]");
      break;
    case TEST_XPASS:
      ColoredPrintf(COLOR_RED, "[  XPASS   ]");
      break;
    case TEST_FAIL:
      ColoredPrintf(COLOR_RED, "[  FAILED  ]");
      break;
    case TEST_XFAIL:
      ColoredPrintf(COLOR_YELLOW, "[  XFAIL   ]");
      break;
    case TEST_TIMEOUT:
      ColoredPrintf(COLOR_RED, "[ TIMEOUT  ]");
      break;
    case TEST_NONE:
      ERROR("Test result is TEST_NONE, this should not be possible.\n");
      exit(1);
  }

  printf(" %s", name_.c_str());
  if (::testing::GTEST_FLAG(print_time)) {
    printf(" (%" PRId64 " ms)", (end_ns_ - start_ns_) / kNsPerMs);
  }
  printf("\n");

  printf("%s", output_.c_str());
  fflush(stdout);
}

void Test::ReadUntilClosed() {
  std::vector<char> buffer(4096);
  while (fd_ != -1) {
    ssize_t bytes = TEMP_FAILURE_RETRY(read(fd_, buffer.data(), buffer.size() - 1));
    if (bytes < 0) {
      if (errno == EAGAIN) {
        continue;
      }
      ERROR("Unexpected failure from read: %s\n", strerror(errno));
      exit(1);
    }
    if (bytes == 0) {
      CloseFd();
    } else {
      buffer[bytes] = '\0';
      output_ += buffer.data();
    }
  }
}
