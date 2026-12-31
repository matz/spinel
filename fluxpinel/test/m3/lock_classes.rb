require "monitor"

mutex = Mutex.new
monitor = Monitor.new
[mutex, monitor, Monitor.new, Thread::Mutex.new, monitor, mutex].each do |lock|
  p [lock.class, lock.instance_of?(Thread::Mutex), lock.instance_of?(Monitor)]
end
