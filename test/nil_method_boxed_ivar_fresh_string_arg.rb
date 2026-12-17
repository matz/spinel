# A method added to NilClass, called with a fresh String argument on an
# instance variable that may be a String or nil.
class NilClass
  def foo(x)
    [:nil, x]
  end
  def bar(*a) = a.size
  def try(*a, &b) = nil
end
@s = "Hello" if ARGV.size > 99
p @s.foo("a".dup)
p @s.foo(+"a")
p @s.bar("a".dup, +"b")
p @s.try(:sub, "llo".dup, "y")
p @s.foo((@s = "x".dup; "b".dup))
p @s
class T
  def setup = @t = "Hello"
  def run = @t.foo("x".dup)
  def run2 = @t.try(:sub, ("emi".dup; "llo"), "y")
end
p T.new.run
p T.new.run2
