class Opts < Struct
  def self.memoized(key) = "memo #{key}"
  def self.build(*args) = new(*args)

  def total = a + b
  def to_s = "Opts(#{super})"
end

Sub = Opts.new(:a, :b)
s = Sub.new(1, 2)
p s
p Sub.memoized(:x), Sub.build(3, 4)
p Sub.superclass, Sub.ancestors.take(3)
p Sub.members, s.members, s.to_a, s[0], s[:b], s["a"]
s[:a] = 10
s[1] = 20
p s, s.total, s.to_s
s.each { |v| p v }
p s == Sub.new(10, 20), s == Sub.new(1, 2)
p s.is_a?(Opts), s.is_a?(Struct), Sub.instance_method(:total).owner

class Pair < Opts.new(:l, :r)
  def initialize(l, r = 0)
    super
  end

  def self.zero = new(0)
  def sum = l + r
end
q = Pair.new(5)
p q, q.sum, Pair.zero, Pair.members, Pair.memoized(1)

Kw = Opts.new(:x, keyword_init: true) do
  def double = x * 2
end
k = Kw.new(x: 4)
p k, k.double
begin
  Sub.new(1, 2, 3)
rescue ArgumentError => e
  p e.message
end

class Hooked < Struct
  def self.inherited(sub)
    super
    puts "inherited #{sub.superclass} #{sub.name.inspect}"
  end
end
H = Hooked.new(:u, :v)
p H.new(1, 2)
