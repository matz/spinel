# A blockless cycle on an object of the program runs its #each only as far as
# the cycle is read, and hands on the values one yield gives as one Array.
class Endless
  include Enumerable
  def each; n = 0; loop { yield(n += 1) }; end
  def size = Float::INFINITY
end
p Endless.new.cycle.first(3), Endless.new.cycle.take(2)
e = Endless.new.cycle(2)
p e.next, e.next, e.size

class Loud
  include Enumerable
  def each; puts "each"; yield 1; yield 2; end
end
l = Loud.new.cycle(2)
puts "made"
p l.next, l.next, l.next, l.next
begin
  l.next
rescue StopIteration
  puts "end"
end

class Pair; include Enumerable; def each; yield 1, 2; yield 3, 4; end; end
q = Pair.new
p q.cycle(2).map { |a| a }, q.cycle(2).map { |*a| a }, q.cycle.first(3)
p q.cycle(2).map { |a, b| b }
r = [q, 1][0]
p r.cycle(2).map { |*a| a }, r.cycle(2).select { |a| a }
p r.cycle.lazy.map { |a| a }.first(3)
