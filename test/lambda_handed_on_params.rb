# A lambda handed on by yield, super, break or a method that answers it takes whatever it is called with there.
def one = yield(->(x) { p x })
one { |f| f.call("s") }
one { |f| f.([1, "t"]) }
one { |f| f[:u] }
one { |f| f.yield(2.5) }
one { it.call(nil) }
one { |f| [7].each { |i| f.call(i) } }

def two
  l = lambda { |x| x }
  yield 1, l
end
p two { |_, f| f.call("s") }

def collected
  r = []
  yield(->(x) { r << x })
  r
end
p(collected { |f| { a: 1 }.each { |x| f.(x) } })
p(collected { |f| [1, 2].each { |x| f.(x) } })

def procs(a)
  yield(proc { |x, y| p [x, y] })
  yield(proc { |(m, n)| p [m, n] })
  yield(proc { p _1 })
  yield(a ? ->(x) { p x } : nil)
  yield(a && ->(x) { p x })
end
procs(true) { |f| f.call([1, "s"]) }

class Holder
  def go
    yield(->(x) { @v = x })
    p @v
  end
end
Holder.new.go { |f| f.call("s") }
Holder.new.go { |f| f.call([1]) }

class Runner
  def initialize(f) = @f = f
  def run(x) = @f.call(x)
end
class Printer < Runner
  def initialize = super(->(x) { p x })
end
Printer.new.run("s")
Printer.new.run(1..2)

f = [1].each { break ->(x) { p x } }
f.call("s")
f = loop { break ->(x) { p x } }
f.call([1])
f = while true do break ->(x) { p x } end
f.call(:w)

->(x) { p x }.then { |g| g.call("s") }
->(x) { p x }.tap { |g| g.call([1]) }
f = ->(x) { p x }
f.then { |g| g.call("s") }
f.tap { _1.call(2.5) }
->(x) { p x }.yield_self { |g| g.call("s") }
f = ->(x) { p x }.itself
f.call("s")
f = ->(x) { p x }.freeze
f.call("s")
f = ->(x) { p x }.dup
f.call("s")
f = ->(x) { p x }.clone
f.call("s")

class Kept
  @@f = ->(x) { p x }
  def go(x) = @@f.call(x)
end
Kept.new.go("s")
Kept.new.go(3)
