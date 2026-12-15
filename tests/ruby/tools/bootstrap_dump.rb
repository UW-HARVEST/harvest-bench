# Writes the table of the bootstraptest assertions (gtest_suite/bootstrap.txt
# without the exit status column) to stdout. Run it with the reference
# interpreter:
#
#   ruby bootstrap_dump.rb <upstream/bootstraptest> <file>...
#
# It defines the assertion methods of upstream bootstraptest/runner.rb so
# that they record their arguments, and loads each test file. One line per
# assertion, fields separated by a tab:
#
#   file  line  kind  option  flags  timeout  signals  expected  source
#
# kind: equal, match, not_match, syntax, exit, finish. flags: "f" when the
# program gets the frozen_string_literal comment; for match and not_match
# also the options of the pattern (i, m, x). signals: the signals that an
# exit assertion ignores. Bytes outside of printable ASCII, the backslash and
# the tab are written as backslash escapes.
dir = ARGV.shift
$rows = []

def harvest_escape(s)
  s.to_s.b.gsub(/[^\x20-\x7e]|\\/n) do |c|
    case c
    when "\\" then "\\\\"
    when "\n" then "\\n"
    when "\t" then "\\t"
    when "\r" then "\\r"
    else "\\x%02x" % c.ord
    end
  end
end

def harvest_add(kind, src, expected: "", opt: "", flags: "", timeout: "", signals: [])
  loc = caller_locations(2, 1).first
  $rows << [File.basename(loc.path), loc.lineno, kind, opt, flags, timeout,
            signals.join(","), expected, src]
end

def harvest_pattern_flags(re)
  f = +""
  f << "i" if re.options & Regexp::IGNORECASE != 0
  f << "m" if re.options & Regexp::MULTILINE != 0
  f << "x" if re.options & Regexp::EXTENDED != 0
  f
end

def assert_equal(expected, testsrc, message = "", opt = "", **argh)
  unknown = argh.keys - [:frozen_string_literal]
  raise "unknown options #{unknown}" unless unknown.empty?
  harvest_add("equal", testsrc, expected: expected, opt: opt,
              flags: argh[:frozen_string_literal] ? "f" : "")
end

def assert_match(pattern, testsrc, message = "")
  harvest_add("match", testsrc, expected: pattern.source, flags: harvest_pattern_flags(pattern))
end

def assert_not_match(pattern, testsrc, message = "")
  harvest_add("not_match", testsrc, expected: pattern.source,
              flags: harvest_pattern_flags(pattern))
end

def assert_valid_syntax(testsrc, message = "")
  harvest_add("syntax", testsrc, opt: "-c")
end

def assert_normal_exit(testsrc, *rest, timeout: nil, **opt)
  raise "unknown options #{opt.keys}" unless opt.empty?
  _message, ignore_signals = rest
  harvest_add("exit", testsrc, timeout: timeout.to_s, signals: ignore_signals || [])
end

def assert_finish(timeout_seconds, testsrc, message = "")
  harvest_add("finish", testsrc, timeout: timeout_seconds.to_s)
end

def flunk(message = "")
  harvest_add("flunk", "")
end

# A diagnostic of the upstream driver, not an assertion.
def show_limit(testsrc, opt = "", **argh)
end

def target_platform
  RUBY_PLATFORM
end

ARGV.each { |f| load File.join(dir, f) }
$rows.each { |r| puts r.map { |x| harvest_escape(x) }.join("\t") }
