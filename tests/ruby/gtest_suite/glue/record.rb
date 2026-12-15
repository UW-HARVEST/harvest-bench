# The record channel of the probes. The suite (tests.cc) gives the path of the
# record file and a token in the environment. Each record is one line that
# starts with the token, written with one write call to a file opened in
# append mode. Only the process that loaded the probe writes records: a child
# made by fork has another process id.
module HarvestRecord
  path = ENV.delete("HARVEST_RECORD") or abort "HARVEST_RECORD is not set"
  TOKEN = ENV.delete("HARVEST_TOKEN") or abort "HARVEST_TOKEN is not set"
  FILE = File.open(path, File::WRONLY | File::APPEND | File::CREAT, 0600)
  FILE.sync = true
  PID = Process.pid
  select = ENV.delete("HARVEST_SELECT")
  # The selected items, one per line. Without a list, every item runs.
  SELECTED = select && File.readlines(select, chomp: true).to_h { |l| [l, true] }

  def self.write(*fields)
    return unless Process.pid == PID
    FILE.syswrite("#{TOKEN} #{fields.join(' ')}\n")
  end

  def self.hex(text)
    text.b.unpack1("H*")
  end

  # The end record: the process came to its normal end. It is registered
  # before a test framework loads, so it runs after the at_exit blocks of the
  # framework and of the tests.
  at_exit { write("Z") }
end
