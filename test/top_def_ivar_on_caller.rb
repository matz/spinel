# A top-level def is a method of Object's: its instance variables are those of
# the object it runs on, main's only where main calls it.
def logger = @logger ||= [].tap { puts "made" }
def count = @n = (@n || 0) + 1
def seen = defined?(@n)
def pair(v)
  @a, (@b, l), *@r = v
  [@b, @a, l]
end
def through = count
def late = @w = :late
class A
  attr_reader :n, :a, :b, :r, :w
  def log(m) = logger << m
  def go = [count, count, through]
  def split = pair([1, [2, 3], 4, 5])
  def sent = send(:count)
  def meth = method(:count).call
end
class B
  p seen
  count
  p @n, seen
  def self.up = through
end
x = A.new
y = A.new
x.log(1)
x.log(2)
y.log(3)
logger << 4
p x.log(5), y.log(6), logger, @logger
p x.go, y.n, x.n, x.sent, x.meth, @n, seen
p B.up, @n
p count, @n, seen, x.n
p x.split, x.a, x.b, x.r, @a, @r
p pair([:a, [:b, :c]]), @a, @b, @r
b = proc { late }
x.instance_eval(&b)
p x.w, @w
@n = 10
p count, through, @n
@n = "s"
p @n, seen
