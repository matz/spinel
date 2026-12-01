# SizedQueue#push with timeout: returns nil when the queue stays full, and
# a call on that nil raises NoMethodError

s = SizedQueue.new(1)
s << 1
r = s.push(2, timeout: 0)
p r
p r.nil?
p r.is_a?(SizedQueue)
begin
  r.size
rescue NoMethodError => e
  p e.message
end
p s.push(2, false, timeout: 0)
p s.enq(2, timeout: 0).class

# a push that fits returns the queue
t = SizedQueue.new(3)
r = t.push(1, timeout: 0)
p r.equal?(t)
p r.size if r
p t.push(2, timeout: 0).push(3).size

# a pop that times out returns nil
p t.pop(timeout: 0)
p Queue.new.pop(timeout: 0)
