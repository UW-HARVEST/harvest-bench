# Runs one RubySpec file with MSpec in the interpreter under test and writes
# one start record and one end record for each example.
#
#   ruby mspec_probe.rb <upstream directory> <spec file under spec/ruby>
#
# Records (see record.rb):
#   L                       MSpec is loaded
#   B <n> <hex>             example starts: <hex> is its full description,
#                           <n> counts the examples of the file with the same
#                           description, from 1
#   E <n> <hex> <P|F>       example ends: P when the example passed and no
#                           hook or mock check of the example raised
#   X                       an exception outside of an example
#   Z                       the process came to its end
require_relative "record"

upstream = ARGV.shift
file = ARGV.shift
$LOAD_PATH.unshift "#{upstream}/spec/mspec/lib"
require "mspec/commands/mspec-run"
require "mspec/runner/mspec"
require "mspec/runner/example"

# Selection: an example is identified by its description and its number among
# the examples with the same description, in definition order.
module HarvestExampleId
  COUNT = Hash.new(0)

  def harvest_id
    @harvest_id ||= begin
      hex = HarvestRecord.hex(description)
      "#{COUNT[hex] += 1} #{hex}"
    end
  end

  def filtered?
    id = harvest_id
    return true if super
    HarvestRecord::SELECTED ? !HarvestRecord::SELECTED.key?(id) : false
  end
end
ExampleState.prepend(HarvestExampleId)

class HarvestProbe
  def before(state)
    @id = state.harvest_id
    @passed = false
    @raised = false
    HarvestRecord.write("B", @id)
  end

  def passed(state, example)
    @passed = true
  end

  def exception(exception_state)
    if @id
      @raised = true
    else
      HarvestRecord.write("X")
    end
  end

  def after(state)
    HarvestRecord.write("E", @id, @passed && !@raised ? "P" : "F")
    @id = nil
  end
end

probe = HarvestProbe.new
[:before, :passed, :exception, :after].each { |event| MSpec.register event, probe }

HarvestRecord.write("L")
ARGV.replace(["-B", "#{upstream}/spec/ruby/default.mspec", "#{upstream}/spec/ruby/#{file}"])
MSpecRun.main
