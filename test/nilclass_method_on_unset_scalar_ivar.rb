# A method added to NilClass, called on a top-level or class-level Integer or Float ivar a skipped write leaves nil
class NilClass
  def foo
    :nil_foo
  end
  def bar(x) = [:nil_bar, x]
end

@s = 1 if ARGV.size > 99
p @s
p @s.foo
p @s.bar(2)
@f = 1.5 if ARGV.size > 99
p @f.foo
class K
  @c = 3 if ARGV.size > 99
  p @c.foo
end
@s = 5
p @s.bar(3) rescue p $!.class
