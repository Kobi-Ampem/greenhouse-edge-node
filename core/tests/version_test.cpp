#include "gh/version.hpp"

#include <gtest/gtest.h>

#include <string>

TEST(Version, IsSemantic) { EXPECT_EQ(std::string(gh::kVersion).find('.'), 1u); }
