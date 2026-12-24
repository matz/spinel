class Coll
  include Enumerable
  include Comparable
  attr_reader :a
  def initialize(*a) = @a = a
  def each(&b) = @a.each(&b)
  def <=>(o) = @a.size <=> o.a.size
  def method_missing(name, *args, &b) = "MM:#{name}"
  def respond_to_missing?(*) = true
end
c = Coll.new(3, 1, 2)
d = Coll.new(1)
p(c < d)
p c.between?(d, c)
r = []
c.each_with_index { |x, i| r << [x, i] }
p r
p c.to_set.size
