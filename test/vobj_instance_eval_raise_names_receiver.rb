# A call no method answers in an instance_eval or instance_exec block
# raises naming the block's receiver, not the object of the method that
# wrote it: the receiver's object escapes into the exception, and the
# writer's class keeps its value layout.
class O
  def initialize(n) = (@n = n)
  def n = @n
end
class T
  def initialize(a) = (@a = a)
  def a = @a
  def ie(o) = o.instance_eval { missing_b }
  def ix(o) = o.instance_exec(1) { |x| missing_a(x) }
  def ix0(o) = o.instance_exec { missing_c }
end
t = T.new(5)
o = O.new(9)
begin; t.ie(o); rescue NameError => e; p e.message, e.receiver.n; end
begin; t.ix(o); rescue NoMethodError => e; p e.message, e.receiver.n; end
begin; t.ix0(o); rescue NameError => e; p e.message, e.receiver.n; end
p t.a

# the receiver is the object itself, which initialize goes on writing
class Cell
  def initialize
    @n = 7
    setup
    @n = 8
  end
  def setup = tap_it { (zz rescue $e = $!) }
  def n = @n
  def tap_it(&b) = instance_exec(&b)
end
p Cell.new.n, $e.receiver.n
