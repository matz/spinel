# a class << o, a define_singleton_method and an extend, each on its own time
class Sack
  attr_reader :n
  def initialize(n) = @n = n
  def first = 3
  def max = 4
  def each = yield(1)
  def to_s = "bag"
end
module Loud
  def to_s = "LOUD " + super
end
def sk(v) = [v.first, v.max, v.to_s, v.n]
o = Sack.new(5)
q = Sack.new(6)
p sk(o)
def o.first = 9
p sk(o), sk(q)
class << o
  def max = super + 100
  def extra = :extra
end
p sk(o), o.extra
p sk(o)
o.extend(Loud)
p sk(o), sk(q)
def o.n = 77
p sk(o), sk(q)
c = o.clone
d = o.dup
p sk(c), sk(d)
