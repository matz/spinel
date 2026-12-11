# The order an exception's ivars are first assigned in: an initialize that
# is redefined, a conditional write, a subclass of a subclass, and a
# re-raise through a rescue that names no class.
class E < StandardError
  def initialize(m) = (@a = 1; @b = 2; super)
end
x = E.new("x")
class E
  def initialize(m) = (@b = 2; @a = 1; super)
end
y = E.new("y")
p x.instance_variables, y.instance_variables

class C < StandardError
  def initialize(f)
    @a = 1
    @b = 2 if f
    @c = 3
    @b = 4 unless f
    super("c#{f}")
  end
end
[true, false].each do |f|
  begin
    raise C.new(f)
  rescue C => e
    p e.message, e.instance_variables
  end
end

class D < C
  def initialize(f)
    @z = 9 unless f
    super
    @y = 8
  end
end
p C.new(true).instance_variables, C.new(false).instance_variables
p D.new(true).instance_variables, D.new(false).instance_variables
begin
  raise D.new(false)
rescue C => e
  p e.instance_variables, e.class
end

def reraise(f)
  raise C.new(f)
rescue C => e
  e.instance_variable_set(:@d, 5)
  raise e
end
[true, false].each do |f|
  begin
    reraise(f)
  rescue => e
    p e.instance_variables
  end
end
p C.new(false).dup.instance_variables

# an exception that is only inspected: no ivar shown, none ranked
class Q < StandardError
  def initialize(f) = (@a = 1; @b = 2 if f; @c = 3; @b = 4 unless f; super("q"))
end
begin
  raise Q.new(true)
rescue => e
  p e
end

# a class raised by Thread#raise is built with its initialize
class P < StandardError
  def initialize(m = "p") = (@a = 1 if m == "x"; @b = 2; @a = 3 unless m == "x"; super)
end
K = Class.new(P) { def initialize(m = "k") = (super; @k = 1) }
[P.new, K.new, K.new("x")].each { |x| begin; raise x; rescue P => e; p e.instance_variables; end }
class T < P
  def initialize(m = "t") = (@t = 9; super)
end
ready = Queue.new
th = Thread.new { begin; ready << 1; sleep; rescue P => e; p e.instance_variables; end }
ready.pop
th.raise(T)
th.join

# Thread#raise(Cls) is Cls.exception: the class's own, its initialize, and
# a class nothing else constructs
class U < StandardError
  def initialize(m = "u") = (@a = 1; super)
end
class W < StandardError
  def initialize(m = "w") = (@a = 1 if m == "x"; @b = 2; @a = 3 unless m == "x"; super)
  def self.exception(*) = new("x")
end
[U, W].each do |k|
  ready = Queue.new
  th = Thread.new { begin; ready << 1; sleep; rescue => e; p [e.class, e.message, e.instance_variables]; end }
  ready.pop
  k == U ? th.raise(U) : th.raise(W)
  th.join
end

# a thread that has ended takes no exception: K.exception does not run
class V < StandardError
  def self.exception(*) = (puts "built"; new)
end
th = Thread.new {}
th.join
p th.raise(V)

# the ranks survive the counter's rollover (65,535 assignments) in an exception
class R < StandardError
  def initialize(f) = (@p = 1; @q = 2 if f; @r = 3; @q = 4 unless f; super("r"))
  attr_accessor :q
end
rx = R.new(false)
70000.times { rx.remove_instance_variable(:@q); rx.q = 9 }
rx.remove_instance_variable(:@p)
rx.instance_variable_set(:@p, 5)
p rx.instance_variables
