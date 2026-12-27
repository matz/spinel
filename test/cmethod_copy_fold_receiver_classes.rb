# A class method the parent defines calls one a subclass overrides, and goes on
# to call a method on the answer: the override's answer is of another class
# than the parent's, and each class's own is reached.
class Ant
  def foo = "ant"
  def self.make(v) = "make ant #{v}"
end
class Bee
  def foo = "bee"
  def self.make(v) = "make bee #{v}"
end
# another class with the names, which neither answers
class Cow
  def foo(x) = "cow #{x}"
  def self.make(v) = v + 1
end

class Rec
  def self.item = [Ant.new, 1]
  def self.kind = Ant
  def self.kinds = [Ant, 1]
  def self.wrap(s) = "<#{s}>"
  def self.tag = "r"

  def self.go(v)
    x = item
    "#{v} #{x.first.foo}"
  end
  def self.inside(v) = wrap("#{v}#{item.first.foo}")
  def self.twice(v) = go(v) + inside(v + 1)
  def self.built(v) = kind.make(v)
  def self.first_built(v) = kinds.first.make(v)
  def self.one(v) = "#{tag}#{v}"
  def self.two(v) = one(v) + one(v + 1)
  def self.in_lambda(v)
    l = ->(x) { "#{tag}-#{x}-#{item.first.foo}" }
    l.call(v)
  end
  def self.in_block(v) = v.map { |x| "#{tag}:#{x}:#{item.first.foo}" }
  def self.in_procs(v) = [v].map { |x| proc { "#{tag}#{x}" } }.map(&:call)
end

class User < Rec
  def self.item = [Bee.new, 1]
  def self.kind = Bee
  def self.kinds = [Bee, 1]
  def self.wrap(s) = "[#{s}]"
  def self.tag = "u"
end

class Admin < User
end

p Cow.new.foo(1), Cow.make(1)
p Rec.go(1), User.go(2), Admin.go(3)
p Rec.inside(1), User.inside(2), Admin.inside(3)
p Rec.twice(1), User.twice(4), Admin.twice(6)
p Rec.built(1), User.built(2), Admin.built(3)
p Rec.first_built(1), User.first_built(2), Admin.first_built(3)
p Rec.two(1), User.two(4), Admin.two(6)
p Rec.in_lambda(1), User.in_lambda(2), Admin.in_lambda(3)
p Rec.in_block([1]), User.in_block([2]), Admin.in_block([3])
p Rec.in_procs(1), User.in_procs(2), Admin.in_procs(3)
[Rec, User, Admin].each { |k| p k.go(7), k.twice(8), k.built(9), k.two(10) }
