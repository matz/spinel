# A raise aimed at main while an exit in another thread is on its way to main
# took the exit's place in the one slot main has: the rescue below caught it
# and main went on, with nothing left to end it. The exit is raised first and
# ends main; the raise waiting behind it is taken as the program ends, so it
# is the error printed after the hooks.
at_exit { puts "at_exit ran" }

m = Thread.current
begin
  # Nothing is raised in main inside this block, so the exit and the raise
  # behind it are both queued on main when it ends, in that order.
  Thread.handle_interrupt(Object => :never) do
    t1 = Thread.new { exit 4 }
    t2 = Thread.new do
      Thread.pass while t1.alive?
      m.raise("boom")
    end
    Thread.pass while t2.alive?
  end
  puts "must not print"
rescue RuntimeError => e
  puts "rescued #{e.message}"
end
puts "must not print either"
