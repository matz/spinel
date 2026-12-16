# A Monitor is not a Thread::Mutex: its class, is_a?, ===, when and inspect
# say Monitor; and a SizedQueue is told from a Queue by ===.
require "monitor"
m = Monitor.new
x = Thread::Mutex.new
p m.class, x.class
p m.is_a?(Monitor), m.kind_of?(Thread::Mutex), x.is_a?(Monitor), x.is_a?(Mutex)
p m.instance_of?(Monitor), x.instance_of?(Monitor), x.instance_of?(Thread::Mutex)
p Monitor === m, Monitor === x, Thread::Mutex === m, Thread::Mutex === x
p Monitor, Monitor.name
p m.class == Monitor, x.class == Monitor
p m.class.ancestors.include?(Thread::Mutex), Monitor.ancestors.take(1)
p m.inspect.start_with?("#<Monitor:0x"), x.inspect.start_with?("#<Thread::Mutex:0x")
a = [m, x, 1]
a.each { |v| p [v.class, v.is_a?(Monitor), Monitor === v, v.instance_of?(Monitor)] }
n = [nil, m][ARGV.size]
p n.class
case m
when Thread::Mutex then p :mutex
when Monitor then p :monitor
end
q = ARGV.empty? ? Thread::SizedQueue.new(1) : Thread::Queue.new
p Thread::SizedQueue === q, Thread::Queue === q, SizedQueue === q
case q
when SizedQueue then p :sized
else p :plain
end
