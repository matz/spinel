# A method whose default argument (or body) defines the method again
# changes it only when that code runs, also in a class that includes,
# prepends or extends a builtin module (Comparable, Enumerable, Kernel,
# Math): the module has no method of the name, so the mixin defines none.
class D
  include Comparable
  def foo(x = (def foo = "hello"; 1)) = x
end
d = D.new
p d.foo(42)
p d.foo
p d.foo

class DE
  include Enumerable
  def foo(x = (def foo = "enum"; 2)) = x
end
de = DE.new
p de.foo(7), de.foo, de.foo

class DK
  include Kernel
  def foo(x = (def foo = "kernel"; 3)) = x
end
dk = DK.new
p dk.foo(8), dk.foo, dk.foo

class DM
  include Math
  def foo(x = (def foo = "math"; 4)) = x
end
dm = DM.new
p dm.foo(9), dm.foo, dm.foo

class DP
  prepend Comparable
  def foo(x = (def foo = "prepended"; 5)) = x
end
dp = DP.new
p dp.foo(10), dp.foo, dp.foo

class DX
  extend Comparable
  def foo(x = (def foo = "extended"; 6)) = x
end
dx = DX.new
p dx.foo(11), dx.foo, dx.foo

# an include that never runs changes nothing either
class DC
  include Comparable if ARGV.size > 99
  def foo(x = (def foo = "dead"; 12)) = x
end
dc = DC.new
p dc.foo(13), dc.foo, dc.foo

# a def in the body of another method of the class
class F
  include Comparable
  def bar
    def foo = "from bar"
    1
  end
  def foo(x) = x
end
f = F.new
p f.foo(5)
p f.bar
p f.foo

# a def in the method's own body
class G
  include Enumerable
  def foo(x = 5)
    def foo = "again"
    x
  end
end
g = G.new
p g.foo(42)
p g.foo
