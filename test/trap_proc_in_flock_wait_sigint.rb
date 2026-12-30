require "tmpdir"

# SIGINT arrives while a USR1 trap runs during a blocking flock.
# Finish the sort before leaving the wait with Interrupt.
$stdout.sync = true
me = Process.pid
path = File.join(Dir.tmpdir, "sp_trap_in_flock_sigint_#{me}.lock")
File.write(path, "")
held_r, held_w = IO.pipe
in_r, in_w = IO.pipe
big = Array.new(1_500_000) { |i| (i * 1103 + 13) % 1_000_003 }
trap(:USR1) do
  in_w.puts "in the proc"
  low = big.sort[0]
  puts "sorted, from #{low}"
end
pid = fork do
  held_r.close
  in_w.close
  File.open(path) do |f|
    f.flock(File::LOCK_EX)
    held_w.puts "held"
    sleep 0.1
    Process.kill(:USR1, me)
    in_r.gets
    Process.kill(:INT, me)
    sleep 5
  end
end
held_w.close
in_r.close
held_r.gets
held_r.close

begin
  File.open(path) { |f| f.flock(File::LOCK_EX); puts "locked" }
rescue Interrupt => e
  puts "rescued #{e.class}"
end
Process.kill(:KILL, pid)
Process.wait pid
File.delete(path)
