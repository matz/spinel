# An inherited class method that calls a method on what an overridden class
# method answers: each subclass's own answer is of another class.
class A1
  def foo = "a1"
end
class B1
  def foo = "b1"
end
class C1
  def foo(x) = "c1"
end
class Rec
  def self.pick = [A1.new, 1]
  def self.go(v)
    x = pick
    "#{v} #{x.first.foo}"
  end
end
class U < Rec
  def self.pick = [B1.new, 1]
end
p Rec.go(1), U.go(2), C1.new.foo(1)
