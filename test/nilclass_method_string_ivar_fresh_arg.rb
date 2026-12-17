# A NilClass method called with a fresh String on an ivar that may be a String or nil
class NilClass
  def foo(x)
  end
  def try(*a) = a.size
end

@s = "Hello" if ARGV.size > 99
p @s.foo("a".dup)
p @s.foo(+"a")
p @s.try(:sub, "llo".dup, "y")
class K
  def setup = @s = "Hello"
  def run = @s.foo("a".dup)
end
p K.new.run
@s = "Hello"
p((@s.foo("a".dup) rescue $!.class))
