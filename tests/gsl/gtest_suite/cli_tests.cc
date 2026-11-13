// Tests of the gsl-histogram command-line program.
//
// GslHistogramCli.UpstreamScript is the upstream test (test_gsl_histogram.sh
// in GSL 2.8, kept in upstream/) written in C++. The other tests were written
// for this suite from gsl-histogram.c and the GSL manual (histogram chapter):
// the usage message, the default number of bins, the exclusive upper bound,
// and how the program reads its input. Each expected output is derived from
// that documented behavior.
#include <gtest/gtest.h>

#include <harvest_bin.h>

#include <cstdio>
#include <string>
#include <vector>

namespace {

harvest_bin::Result Run(std::vector<std::string> args, const std::string& in) {
  harvest_bin::Request q;
  q.args = std::move(args);
  q.stdin_data = in;
  return harvest_bin::run(q);
}

const char kUsage[] =
    "Usage: gsl-histogram xmin xmax [n]\n"
    "Computes a histogram of the data on stdin using n bins from xmin to xmax.\n"
    "If n is unspecified then bins of integer width are used.\n";

void ExpectHistogram(std::vector<std::string> args, const std::string& in,
                     const std::string& expected) {
  auto r = Run(std::move(args), in);
  ASSERT_TRUE(r.exited(0)) << r.describe();
  EXPECT_EQ(r.out, expected);
  EXPECT_EQ(r.err, "");
}

}  // namespace

// test_gsl_histogram.sh: echo 1 2 2.5 4 | gsl-histogram 1 5 4
TEST(GslHistogramCli, UpstreamScript) {
  ExpectHistogram({"1", "5", "4"}, "1 2 2.5 4\n",
                  "1 2 1\n"
                  "2 3 2\n"
                  "3 4 0\n"
                  "4 5 1\n");
}

TEST(GslHistogramCli, UsageWithoutArguments) {
  ExpectHistogram({}, "", kUsage);
}

TEST(GslHistogramCli, UsageWithOneArgument) {
  ExpectHistogram({"0"}, "1 2 3\n", kUsage);
}

TEST(GslHistogramCli, UsageWithFourArguments) {
  ExpectHistogram({"0", "1", "2", "3"}, "0.5\n", kUsage);
}

TEST(GslHistogramCli, DefaultBinsHaveIntegerWidth) {
  ExpectHistogram({"0", "3"}, "0.5 1.5 1.6 2.5\n",
                  "0 1 1\n"
                  "1 2 2\n"
                  "2 3 1\n");
}

TEST(GslHistogramCli, DefaultBinCountTruncatesTheRange) {
  // n = (int)(2.5 - 0) = 2 bins of width 1.25.
  ExpectHistogram({"0", "2.5"}, "1 1.3 2\n",
                  "0 1.25 1\n"
                  "1.25 2.5 2\n");
}

TEST(GslHistogramCli, ValuesOutsideTheRangeAreIgnored) {
  // The upper end of the range is exclusive: 5 is outside [0, 5).
  ExpectHistogram({"0", "5", "5"}, "0 5 -1 10 4.99\n",
                  "0 1 1\n"
                  "1 2 0\n"
                  "2 3 0\n"
                  "3 4 0\n"
                  "4 5 1\n");
}

TEST(GslHistogramCli, ReadingStopsAtTheFirstNonNumber) {
  ExpectHistogram({"0", "4", "4"}, "1 2 x 3\n",
                  "0 1 0\n"
                  "1 2 1\n"
                  "2 3 1\n"
                  "3 4 0\n");
}

TEST(GslHistogramCli, EmptyInputGivesEmptyBins) {
  ExpectHistogram({"0", "2", "2"}, "",
                  "0 1 0\n"
                  "1 2 0\n");
}

TEST(GslHistogramCli, FractionalBinEdgesArePrintedWithPercentG) {
  ExpectHistogram({"0", "1", "4"}, "0.1 0.3 0.6 0.9\n",
                  "0 0.25 1\n"
                  "0.25 0.5 1\n"
                  "0.5 0.75 1\n"
                  "0.75 1 1\n");
}

TEST(GslHistogramCli, NegativeRange) {
  ExpectHistogram({"-2", "2", "4"}, "-1.5 -0.5 0.5 1.5 1.5\n",
                  "-2 -1 1\n"
                  "-1 0 1\n"
                  "0 1 1\n"
                  "1 2 2\n");
}

TEST(GslHistogramCli, ScientificNotationAndNewlinesBetweenValues) {
  ExpectHistogram({"0", "4", "4"}, "1e0\n2.5E0\n\n3.5e+0 0.5e0\n",
                  "0 1 1\n"
                  "1 2 1\n"
                  "2 3 1\n"
                  "3 4 1\n");
}

TEST(GslHistogramCli, ManyValues) {
  // 1000 values, 100 in the middle of each of 10 bins.
  std::string in;
  for (int k = 0; k < 1000; ++k) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.2f\n", (k % 10) * 0.1 + 0.05);
    in += buf;
  }
  ExpectHistogram({"0", "1", "10"}, in,
                  "0 0.1 100\n"
                  "0.1 0.2 100\n"
                  "0.2 0.3 100\n"
                  "0.3 0.4 100\n"
                  "0.4 0.5 100\n"
                  "0.5 0.6 100\n"
                  "0.6 0.7 100\n"
                  "0.7 0.8 100\n"
                  "0.8 0.9 100\n"
                  "0.9 1 100\n");
}
