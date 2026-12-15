# Monitor does not live under Thread, so `class Thread::Monitor` makes a
# new class, Thread's constant, apart from the builtin Monitor.
class Thread::Monitor
  def hi = "mine"
end

puts Thread::Monitor.new.hi
p Monitor.new.respond_to?(:hi)
