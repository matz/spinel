# A trap's block that waits while another thread runs is still running: a
# second delivery of its signal waits for it to end, as in CRuby.
$stdout.sync = true
q = Queue.new
n = done = 0
Thread.new { loop { sleep 0.01; q << 1 } }
trap(:USR1) do
  k = (n += 1)
  puts "in #{k}"
  Process.kill(:USR1, $$) if k == 1
  3.times { q.pop }
  puts "out #{k}"
  done += 1
end
Process.kill(:USR1, $$)
sleep 0.01 until done == 2
p n
