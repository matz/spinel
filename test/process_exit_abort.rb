# Process.exit, Process.exit! and Process.abort match Kernel's functions.
require "stringio"

begin
  Process.exit
rescue SystemExit => e
  puts "exit0:#{e.status}"
end

begin
  Process.exit(3)
rescue SystemExit => e
  puts "exit3:#{e.status}"
end

begin
  Process.exit(true)
rescue SystemExit => e
  puts "exit_true:#{e.status}"
end

begin
  Process.exit(false)
rescue SystemExit => e
  puts "exit_false:#{e.status}"
end

buf = StringIO.new
$stderr = buf
begin
  Process.abort("boom")
rescue SystemExit => e
  $stderr = STDERR
  puts "abort_msg:#{e.status}:#{e.message}"
end
puts "stderr:#{buf.string.chomp}"

begin
  Process.abort
rescue SystemExit => e
  puts "abort0:#{e.status}"
end

# Process.exit! skips at_exit and exits with the given status.
pid = Process.fork do
  at_exit { puts "must_not_run" }
  Process.exit!(7)
end
_, st = Process.wait2(pid)
puts "exit_bang:#{st.exitstatus}"
# With none, exit! is a failure, where exit is a success.
def bang(k) = k.exit!
[-> { Process.exit! }, -> { exit! }, -> { v = exit!; p v }, -> { bang(Process) }].each do |bare|
  _, st = Process.wait2(Process.fork { bare.call })
  puts "exit_bang0:#{st.exitstatus}"
end

# Through a held class value, including wrong arity.
def call_exit(k)
  k.exit(5)
end

begin
  call_exit(Process)
rescue SystemExit => e
  puts "held_exit:#{e.status}"
end

def call_exit_2(k)
  k.exit(1, 2)
end

class Pair
  def exit(a, b) = a + b
end

puts "pair:#{call_exit_2(Pair.new)}"
begin
  call_exit_2(Process)
rescue ArgumentError => e
  puts "held_ae:#{e.class}"
end
