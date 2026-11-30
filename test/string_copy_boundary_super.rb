# A String an ivar or a global hands to a method that forwards it to a parent
# that appends: through a bare `super`, through `super(*args)`, and from a lambda.
class P
  def app(s, t) = (s << "p"; t << "q"; s)
end
class C < P
  def app(*r) = super
end
class D < P
  def app(*r) = super(*r)
end
class E < P
  def app(...) = super
end
class Box
  def initialize; @s = +"i"; @t = +"j"; end
  def run
    [C, D, E].each do |k|
      f = -> { k.new.app(@s, @t) }
      r = f.call
      p [@s, @t, r.equal?(@s)]
    end
  end
end
$g = +"g"
$h = +"h"
[C, D, E].each { |k| k.new.app($g, $h) }
p [$g, $h]
Box.new.run
