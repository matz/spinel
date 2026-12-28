# a define_method's block in a reopened Array or Hash, or a module one of them
# includes, that stores into self fills what the method is called on
class A1; def hi = 1; end
class A2; def hi = 2; end
class A3; def hi = 3; end
class A4; def hi = 4; end
class A5; def hi = 5; end
class A6; def hi = 6; end
class A7; def hi = 7; end
class A8; def hi = 8; end
class A9; def hi = 9; end
module Grows
  define_method(:grow_mod) { push(A5.new) }
end
class Array
  include Grows
  define_method(:grow) { push(A1.new) }
  define_method(:grow_self) { self << A2.new }
  define_method(:grow_at) { self[size] = A3.new }
  define_method(:grow_in) { [1].each { push(A4.new) } }
  define_method(:grow_old) { push(A6.new) }
  alias_method :grow_new, :grow_old
end
class Hash
  define_method(:fill_one) { self[1] = A7.new }
end
Array.class_eval { define_method(:grow_eval) { push(A8.new) } }
class Holder
  attr_reader :kept
  def initialize = @kept = [0]
  def go = @kept.grow_held
end
class Array
  define_method(:grow_held) { push(A9.new) }
end

a = [0]
a.grow
p a.size, a[1].hi
b = [0]
b.grow_self
p b[1].hi
c = [0]
c.grow_at
p c[1].hi
d = [0]
d.grow_in
p d[1].hi
e = [0]
e.grow_mod
p e[1].hi
f = [0]
f.grow_new
p f[1].hi
g = { 0 => 1 }
g.fill_one
p g[1].hi
h = [0]
h.send(:grow_eval)
p h[1].hi
k = Holder.new
k.go
p k.kept[1].hi
