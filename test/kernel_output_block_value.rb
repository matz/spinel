# spinel: int64
# Kernel's output methods never call a block, so in value position a block is dropped where dropping it runs
# nothing: a literal block, nil, a Symbol, a Proc, or a lambda or proc literal.
def say = puts("said") { raise "not called" }
p say
x = print("a\n") { raise "not called" }
p x
p(p(1) { raise "not called" })
p(p(1, 2) { raise "not called" })
p(pp(3) { raise "not called" })
p(putc(65) { raise "not called" })
p(printf("%d\n", 4) { raise "not called" })
p(p { raise "not called" })

def name = "nm"
y = puts("b", &nil)
y = puts("c", &:upcase)
def g = yield
p g { p(name) { raise "not called" } }
p g { pp([1]) { raise "not called" } }
p g { x = 2**40; p(x, 2) { raise "not called" } }
z = g { p(puts("t")) { raise "not called" } }
p(z ? 1 : 2)
y = puts(name, &->(v) { v })
y = puts(name, &lambda { 2 })
y = puts("i#{name}", &proc { })
y = puts(name)
h = proc { raise "not called" }
y = puts("d", &h)
z = p(name)
p z

class Q
  def bar = 1
  def run
    r = puts("q", &nil)
    r
  end
end
p Q.new.run

# statement position is unchanged
n = 5
puts(name)
puts("e", &n) if n > 9

# the program's own output method still gets the block
class R
  def p(v) = yield(v)
  def run = p(2) { |a| "s#{a}" }
end
puts R.new.run

# an argument that can be nil reads as it does without the block
def at_tail(ar) = p(ar[5]) { 9 }
def returned(ar)
  return p(ar.first) { 9 }
end
def missing(h) = pp(h[:no]) { 9 }
$stdout.puts at_tail([1, 2]).inspect, returned([]).inspect, missing({ a: 1 }).inspect
def pretty(ar) = pp(ar[5]) { 9 }
$stdout.puts pretty([1, 2]).inspect
def yielded = yield
$stdout.puts yielded { putc(321) { 9 } }.inspect
xs = [1, 2]
spread = p(*xs) { 9 }
$stdout.puts spread.inspect
$stdout.puts yielded { p([1].find { |i| i > 3 }) { 9 } }.inspect
