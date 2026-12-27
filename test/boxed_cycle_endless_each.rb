# A blockless cycle on a boxed object runs the object's #each only as far as the cycle is read, and only once.
def b(x) = [x, 1][0]
class Endless
  include Enumerable
  def each
    i = 0
    loop { yield i += 1 }
  end
end
p b(Endless.new).cycle.first(3)
p b(Endless.new).cycle(2).first(3)
p b(Endless.new).cycle.lazy.map { |v| v * 2 }.first(2)
p b(Endless.new).cycle(2).with_index.first(2)
e = b(Endless.new).cycle
p e.next, e.next, e.peek

class Told
  include Enumerable
  def each
    puts "each"
    yield 1
    yield 2
    puts "done"
  end
end
x = b(Told.new)
c = x.cycle(2)
puts "made"
p c.next
p c.next, c.next, c.next
begin
  c.next
rescue StopIteration => s
  p s.result
end
p x.cycle.first(5), x.cycle(3).to_a, x.cycle(0).to_a, x.cycle(-1).to_a

class Empty
  include Enumerable
  def each; end
end
p b(Empty.new).cycle.first(2), b(Empty.new).cycle(3).to_a

# a class that does not include Enumerable has no cycle
class Bare
  def each; yield 1; end
end
begin
  b(Bare.new).cycle
rescue NoMethodError => e
  puts e.message
end
