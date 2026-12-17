# An implicit conversion of a value held in a slot of more than one type
# (a `&` or a `**` operand) raises TypeError once an undef or a
# remove_method has taken the conversion method away.
class D
  def to_proc = proc { |x| x * 10 }
end
d = D.new
d = "s" if ARGV.size > 99
p [1].map(&d)
class D
  undef to_proc
end
p(([1].map(&d) rescue [$!.class, $!.message]))

class Opts
  def to_hash = {a: 1}
end
def kw(**k) = k
def spread(o) = kw(**o)
o = Opts.new
o = true if ARGV.size > 99
p kw(**o)
p spread(o)
spread(true) if ARGV.size > 99
class Opts
  remove_method :to_hash
end
p((kw(**o) rescue [$!.class, $!.message]))
p((spread(o) rescue [$!.class, $!.message]))

class Base
  def to_proc = proc { |x| -x }
end
class Sub < Base
end
s = Sub.new
s = 1 if ARGV.size > 99
p [3].map(&s)
class Base
  undef to_proc
end
p(([3].map(&s) rescue $!.class))
