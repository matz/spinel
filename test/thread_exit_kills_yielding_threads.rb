# main() finishing ends the program, as CRuby's does: the threads still
# alive are killed, after the at_exit hooks, and their ensure clauses run.
# The exit drain waited for every runnable thread, so a thread that only
# yields (Thread.pass in a loop) or computes in a loop the monitor preempts
# was runnable forever and the process never exited, at any worker count.
# Only one thread prints from its ensure, so the output has one order.
started = Queue.new
passer = Thread.new do
  begin
    started << 1
    loop { Thread.pass }
  ensure
    puts "passer ensure"
  end
end
busy = Thread.new { x = 0; loop { x += 1 } }
sleeper = Thread.new { loop { sleep 0.01 } }
q = Queue.new
popper = Thread.new { q.pop; puts "must not print" }
started.pop
at_exit { puts "at_exit 1" }
at_exit { puts "at_exit 2" }
puts "main done"
