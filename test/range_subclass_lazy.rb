# lazy of an object of a class below Range
class R2 < Range; end
class R3 < R2
  def twice = lazy.map { |x| x * 2 }.to_a
end
r = R2.new(1, 3)
p r.lazy.map { |x| x * 2 }.to_a, r.lazy.first(2), r.lazy.select(&:odd?).to_a, r.lazy.eager.class
l = R2.new(1, 3, true).lazy
p l.to_a, l.size, l.map { |x| x + 1 }.to_a
p R2.new(1, nil).lazy.map { |x| x * 2 }.first(2)
p R2.new(1, Float::INFINITY).lazy.reject(&:even?).first(2)
p R2.new("a", "c").lazy.map(&:upcase).to_a
def evens(x) = x.lazy.select(&:even?)
p evens(R3.new(1, 6)).to_a
p R3.new(1, 2).twice
p [R2.new(1, 2), [3, 4], 5..6].map { |x| x.lazy.map { |y| y + 1 }.to_a }
begin
  R2.new(1.5, 2).lazy.to_a
rescue TypeError => e
  puts e.message
end
