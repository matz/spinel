# to_a(n) and each_with_index(n) on a receiver of several classes, where one object has a method of the name of its own.
class Tens
  include Enumerable
  def each(n = 4)
    n.times { |i| yield i * 10 }
    self
  end
end

class Ones
  include Enumerable
  def each(n = 1)
    n.times { |i| yield i }
    self
  end
end

own = Tens.new
def own.to_a(n = 0) = [:own, n]
def own.each_with_index(n = 0)
  yield :own, n
  :mine
end
[own, Tens.new, Ones.new].each do |t|
  p t.to_a(2)
  r = t.each_with_index(1) { |v, i| p [v, i] }
  p r.equal?(t) ? :self : r
end
