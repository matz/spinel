# A blockless Integer#step, Float#step, Range#step and Range#% read as a
# value answers an Enumerator::ArithmeticSequence: its begin, end, step and
# exclude_end?, walked as it is read, and inspected as the call was written.
e = 1.step(10, 3)
p e.class
p e
p e.inspect
p e.to_a, e.size
p e.first(2), e.last, e.last(2), e.last(10)
p e.begin, e.end, e.step, e.exclude_end?
p e == 1.step(10, 3), e.eql?(1.step(10, 3)), e != 1.step(10, 3), e == 1.step(10, 4)
p e == (1..10).step(3), e.hash == (1..10).step(3).hash, e.equal?(1.step(10, 3))
p e.is_a?(Enumerator), e.is_a?(Enumerator::ArithmeticSequence), e.kind_of?(Enumerable)
p e.instance_of?(Enumerator), e.instance_of?(Enumerator::ArithmeticSequence)
case e when Enumerator::ArithmeticSequence then p :aseq else p :other end
case [1].each when Enumerator::ArithmeticSequence then p :aseq else p :other end

# the Enumerable methods walk it through each
p e.map { |x| x * 2 }, e.select(&:even?), e.reject(&:even?)
e.each { |x| print x, " " }
puts
p e.each.class, e.include?(4), e.include?(5)
p e.sum, e.min, e.max, e.count, e.minmax, e.sort, e.take(2), e.drop(2)
p e.each_slice(2).to_a, e.each_cons(2).to_a, e.each_slice(3).size, e.each_cons(3).size
p e.with_index.to_a, e.each_with_index.to_a, e.zip(e)
p e.reduce(:+), e.inject { |a, b| a * b }, e.find { |x| x > 3 }, e.tally
p e.each_with_object([]) { |x, acc| acc << x }, e.take_while { |x| x < 5 }
p e.lazy.map { |x| x + 1 }.first(2)
p e.next, e.next, e.peek
e.rewind
p e.next

# how the call was written
p 1.step(10), 1.step, 1.step(by: 2), 1.step(by: 2, to: 10), 1.step(to: 10, by: 2)
p 1.step(to: 10), 1.step(10, by: 3), 10.step(1, -3), 1.step(nil, 2), 1.step(10, nil)
p 1.0.step(2.0, 0.5), 1.step(2.0, 0.5), 1.0.step(by: 0.5, to: 2.0), 1.0.step, 1.step(by: -1)
p (1..10).step(3), (1...10).step(3), ((1..10) % 3), (1..).step(2), (1...).step(2)
p (1.0..2.0).step(0.5), (1..10).step(2.5), (1..10).step, (1.0..2.0).step, (1..).step

# the values
p 10.step(1, -3).to_a, 1.0.step(2.0, 0.5).to_a, 1.step(2.0, 0.5).to_a, 1.step(10, 2.5).to_a
p (1..10).step(3).to_a, (1...10).step(3).to_a, (1.0..2.0).step(0.5).to_a, (1.0...2.0).step(0.5).to_a
p 3.step(1).to_a, 1.step(3).to_a, 1.0.step(3).to_a, 1.step(3.0).to_a, 5.step(to: 1).to_a
p 1.step(by: 2, to: 5).to_a, 1.step(by: -1, to: -2).to_a, 1.step(-1, -0.5).to_a
p 1.step(10, nil).to_a.size, 1.step(10, nil).step

# an endless one is walked only as far as it is read
p 1.step.first(3), 1.step(by: 2).first(3), (1..).step(2).first(3), 1.step(nil, -2).first(2)
p 1.0.step(by: 0.5).first(3), 1.step(by: 0.5).first(3), 1.step.lazy.map { |x| x * 2 }.first(3)
p 1.step.size, 1.step(by: 2).size, (1..).step(2).size, 1.step(Float::INFINITY, 2).size
p 1.step.end, 1.step.step, 1.step(by: 2).step, (1..).step(2).end, (1..).step(2).exclude_end?

# size, last and the accessors
p 10.step(1, -3).size, 1.0.step(2.0, 0.5).size, (1...10).step(3).size, 10.step(1, 3).size
p 1.step(10, 2.5).size, 1.step(10.5).size, (1.0..2.0).step(0.5).size
p (1...10).step(3).last, 1.0.step(2.0, 0.5).last, 1.step(0, 1).last, 1.step(10, 2.5).last
p 5.step(1, -2).last, 5.step(1, -2).last(2), (1...10).step(3).last(2), 1.0.step(2.0, 0.5).last(2)
p 1.step(-1, -0.5).last(2), (1.0...2.0).step(0.5).last, 10.step(1, 3).last, 10.step(1, 3).to_a
p (1..10).step(3).begin, (1..10).step(3).end, (1..10).step(3).step, (1...10).step(3).exclude_end?
p 1.step(2.0, 0.5).begin, 1.step(2.0, 0.5).end, 1.0.step(2.0, 0.5).step

# equality and hashing by begin, end, step and exclude_end?
p 1.step(10, 3) == 1.0.step(10, 3), 1.step(10, 3) == [1, 4, 7, 10], (1..10).step(3) == (1...10).step(3)
h = { 1.step(10, 3) => :a }
p h[(1..10).step(3)], h[1.step(10, 4)], [1.step(3), 1.step(3), 1.step(4)].uniq.size

def t
  yield
rescue => err
  p [err.class, err.message]
end
t { 1.step(10, 0) }
t { (1..10).step(0) }
t { 1.step(3, 0.0) }
t { 1.step.last }
t { 1.step(10, 3).last(-1) }
t { (..10).step(2).first(2) }
t { e2 = 1.step(4, 3); e2.next; e2.next; e2.next }
t { 1.step(10, 3).dup }

# a step whose values alone are read is those values
p 1.step(10, 3).to_a, 1.step(10, 3).map { |x| x + 1 }, 1.step(10, 3).sum, (1..10).step(3).include?(4)
for i in 1.step(7, 3) do print i, " " end
puts

# held in a container, it is read through the box
x = [1.step(3), 5, (1..4).step(2), (1.0..2.0).step(0.5)]
x.each { |v| p v.class }
y = x[0]
p y.begin, y.end, y.exclude_end?, y.last, y.last(2), y.size, y.to_a
p y == 1.step(3), y.hash == 1.step(3).hash, y.inspect, y.is_a?(Enumerator::ArithmeticSequence)
p y.map { |q| q * 2 }, y.first(2), x[2].begin, x[2].to_a, x[3].exclude_end?, x[3].last

# what a walk answers: each answers the sequence, each_with_index and
# with_index what the step call with a block answers, its receiver
e = 1.step(10, 3)
p e.each { |x| x }.equal?(e), e.each_with_index { |x, i| x }, e.with_index(1) { |x, i| x }
r = (1..10).step(3)
p r.each { |x| x }, r.each_with_index { |x, i| x }, r.with_index { |x, i| x }
p 10.step(1, -3).each_with_index { |x, i| x }
f = 1.0.step(2.0, 0.5)
p f.each { |x| x }.equal?(f), f.each_with_index { |x, i| x }, ((1..10) % 3).with_index { |x, i| x }
w = r.with_index(5)
p w.each { |x, i| x }, r.each_with_index.each { |x, i| x }
p r.each_with_index { |x, i| break x * 10 if x > 3 }
e = 1.step(2)
2.times { e.next }
begin
  e.next
rescue StopIteration => ex
  p ex.result.equal?(e)
end
