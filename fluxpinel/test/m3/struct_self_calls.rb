class Opts < Struct
  def count_members = to_a.size
  def pairs = to_h.map { |k, v| "#{k}=#{v}" }.join(",")
  def names = members
  def total = sum
  def evens = select(&:even?)
  def first_two = values_at(0, 1)
  def each_twice
    each { |v| yield v * 2 }
  end
  def [](key) = super(key.to_sym)
  def []=(key, value)
    super(key.to_sym, value)
  end
  def to_h = super.merge(extra: true)
  def to_a = super.reverse
  def inspect = "Opts:" + super
  def ==(other) = super
end

Sub = Opts.new(:a, :b, :c)
s = Sub.new(1, 2, 3)
p s.count_members, s.pairs, s.names, s.total, s.evens, s.first_two
s.each_twice { |v| p v }
p s["a"], s[:b]
s["c"] = 30
p s.c, s.to_h, s.to_a
puts s.inspect
p s == Sub.new(1, 2, 30), s == Sub.new(1, 2, 3)

class Pair < Struct.new(:l, :r)
  def size_of = size
  def keys = members.map(&:to_s)
  def swap = self.class.new(*to_a.reverse)
  def [](key) = super(key.to_sym)
  def to_h = super.merge(sum: l + r)
  def each = super
end
q = Pair.new(1, 2)
p q.size_of, q.keys, q.swap, q["l"], q.to_h
p q.each.to_a, q.each_pair.to_a
e = q.each
p e.next, e.next

class Data3 < Struct.new(:x)
  def dug = dig(:x)
  def vals = values
  def deconstructed = deconstruct
  def lens = length
end
d = Data3.new([5, 6])
p d.dug, d.vals, d.deconstructed, d.lens

p Struct.new(:a, :b).new(1, 2).each.to_a
p Struct.new(:a, :b).new(1, 2).each_pair.to_a
