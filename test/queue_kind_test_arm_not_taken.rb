# A Queue local tested against a class it is never an instance of: the
# arm not taken is left out, and a SizedQueue test stays a run-time one.
q = Queue.new
if q.is_a?(Float)
  p q * 1.0
end
q = (q.is_a?(Float) ? q * 1.0 : q)
p q.class
s = SizedQueue.new(2)
p(s.is_a?(Integer) ? s + 1 : 2)
p q.is_a?(Queue)
p q.is_a?(SizedQueue)
p q.instance_of?(Queue)
p s.is_a?(Queue)
p s.is_a?(SizedQueue)
p s.instance_of?(Queue)
p s.instance_of?(SizedQueue)
p q.kind_of?(String)
puts "queue" if q.is_a?(Queue)
puts "sized" if s.is_a?(SizedQueue)
puts "not sized" unless q.is_a?(SizedQueue)
