# A raise aimed at main that waited behind an exit came up at the first wait
# inside an at_exit hook, and the rest of the hook did not run. It is taken
# as the program ends, ahead of the hooks: the hook runs to its end and reads
# it as `$!`, it is printed after the hooks, and the status is 1.
at_exit do
  sleep 0.01
  puts "at_exit ran"
  puts "$! is #{$!.message}"
end

m = Thread.current
begin
  # Nothing is raised in main inside this block, so the exit and the raise
  # behind it are both queued on main when it ends, in that order, however
  # the threads are scheduled.
  Thread.handle_interrupt(Object => :never) do
    t1 = Thread.new { exit 4 }
    t2 = Thread.new do
      Thread.pass while t1.alive?
      m.raise("boom")
    end
    Thread.pass while t2.alive?
    puts "t2 done"
  end
  puts "must not print"
rescue RuntimeError => e
  puts "rescued #{e.message}"
end
puts "must not print either"
