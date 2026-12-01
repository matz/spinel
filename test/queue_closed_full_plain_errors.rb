# Queue#pop(true) on a closed empty Queue, SizedQueue#push on a closed full
# SizedQueue, and #max on a plain Queue, on a typed and a boxed receiver.

def closed_empty
  q = Queue.new
  q.close
  q
end

[closed_empty, [closed_empty, 1][0]].each do |q|
  begin
    p q.pop(true)
  rescue ThreadError => e
    p e.message
  end
  begin
    p q.shift(true)
  rescue ThreadError => e
    p e.message
  end
  begin
    p q.deq(true)
  rescue ThreadError => e
    p e.message
  end
  p q.pop, q.pop(false), q.pop(timeout: 0)
end

# a closed Queue with an item returns the item first
q = Queue.new
q << :left
q.close
p q.pop(true)
begin
  q.pop(true)
rescue ThreadError => e
  p e.message
end

flag = [true, false].first
begin
  closed_empty.pop(flag)
rescue ThreadError => e
  p e.message
end
p closed_empty.pop(!flag)

def closed_full
  s = SizedQueue.new(1)
  s << 1
  s.close
  s
end

[closed_full, [closed_full, 1][0]].each do |s|
  begin
    s.push(2, true)
  rescue => e
    p e.class, e.message
  end
  begin
    p s.push(2, timeout: 0)
  rescue => e
    p e.class, e.message
  end
  begin
    p s.push(2, timeout: 0.0)
  rescue => e
    p e.class, e.message
  end
  begin
    p s.push(2, timeout: 0.05)
  rescue => e
    p e.class, e.message
  end
  begin
    p s.push(2)
  rescue => e
    p e.class, e.message
  end
  begin
    s << 2
  rescue => e
    p e.class, e.message
  end
  p s.pop
  # closed with room
  begin
    s.push(2, true)
  rescue => e
    p e.class, e.message
  end
  begin
    p s.push(2, timeout: 0)
  rescue => e
    p e.class, e.message
  end
end

# an open full SizedQueue
o = SizedQueue.new(1)
o << 1
begin
  o.push(2, true)
rescue => e
  p e.class, e.message
end
p o.push(2, timeout: 0), o.push(2, timeout: 0.01)

# a close while a timed push waits
t = SizedQueue.new(1)
t << 1
th = Thread.new do
  Thread.current.report_on_exception = false
  t.push(2, timeout: 5)
end
sleep 0.05
t.close
begin
  th.value
rescue => e
  p e.class, e.message
end

# max on a plain Queue
r = Queue.new
begin
  p r.max
rescue NoMethodError => e
  p e.message, e.receiver.equal?(r), e.name, e.args
end
br = [Queue.new, 1][0]
begin
  p br.max
rescue NoMethodError => e
  p e.message, e.receiver.equal?(br), e.name, e.args
end

class Stack
  def max = 9
  def size = 1
end
[Stack.new, Queue.new, SizedQueue.new(4)].each do |x|
  begin
    p x.max
  rescue NoMethodError => e
    p e.message
  end
end
p SizedQueue.new(3).max, [SizedQueue.new(5), 1][0].max
x = SizedQueue.new(2)
p x.max + 1
x.max = 6
p x.max
