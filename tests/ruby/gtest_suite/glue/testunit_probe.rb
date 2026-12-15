# Runs one upstream test file (Test::Unit) in the interpreter under test and
# writes one start record and one end record for each test method.
#
#   ruby testunit_probe.rb <upstream directory> <test file under test/>
#
# Records (see record.rb):
#   L                       the test framework is loaded
#   B <hex>                 test method starts: <hex> is Class#method
#   E <hex> <P|F>           test method ends: P when it passed (a skipped
#                           method does not pass)
#   Z                       the process came to its end
require_relative "record"

upstream = ARGV.shift
file = ARGV.shift
$LOAD_PATH.unshift "#{upstream}/tool/lib"
require "test/unit"

module HarvestMethodRecord
  def run(runner)
    hex = HarvestRecord.hex("#{self.class}##{__name__}")
    HarvestRecord.write("B", hex)
    result = super
    passed = @passed == true && (result == "." || result == "")
    HarvestRecord.write("E", hex, passed ? "P" : "F")
    result
  end
end
Test::Unit::TestCase.prepend(HarvestMethodRecord)

module HarvestMethodSelect
  def test_methods
    methods = super
    return methods unless HarvestRecord::SELECTED
    methods.select { |m| HarvestRecord::SELECTED.key?(HarvestRecord.hex("#{self}##{m}")) }
  end
end
Test::Unit::TestCase.singleton_class.prepend(HarvestMethodSelect)

HarvestRecord.write("L")
$0 = "#{upstream}/test/runner.rb"
ARGV.replace(["--test-order=alpha", "--excludes-dir=#{upstream}/test/excludes", "--name=!/memory_leak/",
              "#{upstream}/test/#{file}"])
load $0
