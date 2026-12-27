# A private conditional def whose branch did not run makes no method: an
# explicit-receiver call raises the undefined method's NoMethodError, not
# the private method's, with or without a later method_missing.

def pw = :w if ARGV.size > 0
def pr = :r if ARGV.size == 0
o = Object.new
p((o.pw rescue [$!.class, $!.message]))
p((o.pr rescue [$!.class, $!.message]))
def via(o) = (o.pw rescue [$!.class, $!.message])

class K
  private def f = :f if ARGV.size > 0
  private def g = :g if ARGV.size == 0
end
k = K.new
p((k.f rescue [$!.class, $!.message]))
p((k.g rescue [$!.class, $!.message]))

class J
  if ARGV.size > 0
    private def h = :h
  end
end
j = J.new
p((j.h rescue [$!.class, $!.message]))

class Object
  def method_missing(n, *a) = [:omm, n]
end
class K
  def method_missing(n, *a) = [:kmm, n]
end
p((o.pw rescue [$!.class, $!.message]))
p via(o)
p((k.f rescue [$!.class, $!.message]))
p((k.g rescue [$!.class, $!.message]))
p((j.h rescue [$!.class, $!.message]))
