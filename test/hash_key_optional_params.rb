# A Hash key whose #hash or #eql? takes optional parameters
class V
  attr_reader :n
  def initialize(n) = @n = n
  def hash(s = 1) = n.hash
  def eql?(o, y = 2) = o.is_a?(V) && n == o.n
end

class E
  attr_reader :n
  def initialize(n) = @n = n
  def hash = n.hash
  def eql?(o, *rest, strict: true) = o.is_a?(E) && n == o.n && rest.empty? && strict
end

class Pl
  attr_reader :n
  def initialize(n) = @n = n
  def hash = n.hash
  def eql?(o, y = 2) = o.is_a?(Pl) && n == o.n
end

class H
  attr_reader :n
  def initialize(n) = @n = n
  def hash(salt: 0) = (n + salt).hash
end

p({ V.new(1) => :a }[V.new(1)])
p [V.new(1), V.new(1), V.new(2)].uniq.size
p({ E.new(3) => :e }.key?(E.new(3)))
p [E.new(1), E.new(1)].uniq.size
h = { V.new(5) => 1 }
h[V.new(5)] += 1
p h.size, h.values
k = H.new(1)
p({ k => :h }[k])
p({ k => :h }[H.new(1)])
p({ Pl.new(7) => :pl }[Pl.new(7)])
p [Pl.new(1), Pl.new(1)].uniq.size

# defaults that read the object
class Rd
  attr_accessor :n
  def initialize(n) = @n = n
  def hash(s = @n) = s
  def eql?(o, y = @n) = y == o.n
end
p({ Rd.new(1) => :rd }[Rd.new(1)])
p [Rd.new(1), Rd.new(1), Rd.new(2)].uniq.size
