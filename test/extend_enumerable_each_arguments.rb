# The arguments of an Enumerable method called on a class that extends Enumerable reach the class's own each.
class K
  extend Enumerable
  def self.each(n = 1, by: 1)
    yield n
    yield n + by
    self
  end
end
class L < K; end
p K.to_a, K.to_a(4), K.to_a(4, by: 3), K.entries(by: 2)
K.each_with_index(5) { |x, i| p [x, i] }
p K.each_with_index(5).to_a
K.each_entry(7) { |x| p x }
K.reverse_each(8) { |x| p x }
p K.map { |x| x * 2 }, K.first, L.to_a(9)

# a required one, and none
class R
  extend Enumerable
  def self.each(n)
    yield n
  end
end
p R.to_a(3)
begin
  R.to_a
rescue ArgumentError => e
  puts e.message
end

# in the singleton class
class Q
  class << self
    include Enumerable
    def each(*a)
      a.each { |x| yield x, 1 }
    end
  end
end
p Q.to_h(:x, :y), Q.to_a
