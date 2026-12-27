# A list of a class's instance methods, the class held in a value, names only
# the methods made by then: not those of an attr_* call or a def under a
# condition that did not run, nor those a later body defines.
class T
  case ARGV.size when 99 then attr_accessor :a end
  attr_reader :r if ARGV.size > 99
  def test_b = 1
  private def test_c = 1 if ARGV.empty?
  private
  attr_reader :pr if ARGV.size > 9
end
def names(klass) = klass.public_instance_methods(false)
p names(T).sort
k = T
p k.instance_methods(false).sort, k.private_instance_methods(false).sort
NAMES = [:a, :a=, :r, :test_b, :test_c, :later, :e, :mm, :mn]
class T
  def self.mk = define_method(:later) { 1 }
end
class U < T
  def e = 2 unless ARGV.empty?
end
module M
  def mm = 1 if ARGV.size > 5
  def mn = 1
end
class V
  include M
end
def show(k)
  p k.instance_methods(false).sort, k.private_instance_methods(false).sort
  p (k.instance_methods & NAMES).sort
  p (k.public_instance_methods(true) & NAMES).sort
end
show(T); show(U); show(M); show(V)
T.mk
show(T); show(U)
def own(k) = k.instance_methods(false).sort
p own(U), own(V)
class U
  def late_u = 1
end
p own(U), own(V)

# accessors a later opening adds, where the first body lists its own methods
class Opened
  def a = 1
  p instance_methods(false).sort
end
p own(Opened)
class Opened
  attr_reader :c
  p own(self)
  attr_accessor :d
end
p own(Opened)
class OpenedSub < Opened
  attr_writer :extra
  p instance_methods(false)
end
p own(Opened), own(OpenedSub)
boxed = Opened
boxed = "s" if ARGV.size > 99
p boxed.instance_methods(false).sort
