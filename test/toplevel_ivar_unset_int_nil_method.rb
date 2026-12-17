# A top-level instance variable that only code that never runs assigns an
# Integer is nil: a NilClass method called on it is nil's.
class NilClass
  def foo = :nil_foo
  def bar(x) = [:nil, x]
end
@s = 1 if ARGV.size > 99
p @s
p @s.foo
p @s.bar(2)
p((@s + 1 rescue $!.class))
@s = 5
p @s.foo rescue p $!.class
p @s + 1
@f = 1.5 if ARGV.size > 99
p @f.foo
@i = 0
while @i < 3
  @i += 1
end
p @i
@k = 2 if ARGV.size > 99
p((@k * 3 rescue $!.class))
