def id(v) = v

r = [Random, 1][0].new(42)
p r.class
p r.seed
p r.rand(1000) == Random.new(42).rand(1000)
p id(Random).new(7).seed
p [Random, 1][0].new(2.9).seed
p [Random, 1][0].new.class

b = [BasicObject, 1][0].new
p b.__id__.is_a?(Integer)
p id(BasicObject).new.__id__.is_a?(Integer)

q = [Thread::SizedQueue, 1][0].new(2)
p q.max
q << 1
q.push(2)
p q.size
p q.pop
p q.class
p id(Thread::SizedQueue).new(1).max

q2 = [Thread::Queue, 1][0].new
q2 << :a
p q2.pop
p q2.class
p [Queue, 1][0].new([1, 2, 3]).size

m = [Thread::Mutex, 1][0].new
p m.locked?
m.synchronize { p m.locked? }
p m.class
p [Mutex, 1][0].new.class

cv = [Thread::ConditionVariable, 1][0].new
p cv.class

begin
  [Thread::SizedQueue, 1][0].new(0)
rescue ArgumentError => e
  p e.message
end
begin
  [Random, 1][0].new("x")
rescue TypeError => e
  p e.message
end
begin
  [BasicObject, 1][0].new(1)
rescue ArgumentError => e
  p e.message
end
