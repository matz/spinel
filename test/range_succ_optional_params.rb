# A Range of objects whose #succ takes only optional parameters
class V
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = n <=> o.n
  def succ(d = 1) = V.new(n + d)
  def inspect = "V#{n}"
end

class W
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = n <=> o.n
  def succ(step: 2, **) = W.new(n + step)
  def inspect = "W#{n}"
end

p (V.new(1)..V.new(3)).to_a
p (V.new(1)...V.new(3)).map(&:n)
(V.new(4)..V.new(5)).each { |v| p v }
p (W.new(0)..W.new(5)).to_a
p (V.new(1)..V.new(9)).first(2)
p (V.new(1)..V.new(3)).include?(V.new(2))

# a default that reads the object
class Rd
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def succ(d = @n) = Rd.new(d + 1)
  def <=>(o) = n <=> o.n
end
p (Rd.new(1)..Rd.new(3)).map(&:n)

# one in a <=> of a class the compiler holds by value
class Vc
  attr_reader :n
  def initialize(n) = @n = n
  def succ = Vc.new(n + 1)
  def <=>(o, k = @n) = k <=> o.n
end
p (Vc.new(1)..Vc.new(3)).map(&:n)
