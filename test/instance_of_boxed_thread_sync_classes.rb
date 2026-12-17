# instance_of? on a boxed value names Thread's Mutex, Queue, SizedQueue
# and ConditionVariable by their top-level constants too.
q = SizedQueue.new(2)
qq = Queue.new
m = Mutex.new
cv = ConditionVariable.new
vals = [q, qq, m, cv, 1]
vals.each do |b|
  p [b.instance_of?(SizedQueue), b.instance_of?(Queue), b.instance_of?(Mutex), b.instance_of?(ConditionVariable),
     b.instance_of?(Thread::SizedQueue), b.instance_of?(Thread::Queue), b.instance_of?(Thread::Mutex), b.instance_of?(Integer)]
end
b = [q, 1][0]
p b.instance_of?(SizedQueue), b.class, b.instance_of?(Queue), b.is_a?(Queue)
