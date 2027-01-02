def plain(m, p)
  c = Array.new(m) { Array.new(p, 0.0) }
  ci = c[0]
  ci[1] += 2.5
  c
end
def timed(m, p)
  c = Array.new(m) { Array.new(p, 0.0) }
  ci = c[0]
  ci[1] += 2.5
  c
end
def nested(m, p)
  c = Array.new(m) { Array.new(p, 0.0) }
  ci = c[0]
  ci[1] += 2.5
  c
end
def branched(m, p)
  c = Array.new(m) { Array.new(p, 0.0) }
  ci = c[0]
  ci[1] += 2.5
  c
end
def outer_local(m, p)
  c = Array.new(m) { Array.new(p, 0.0) }
  ci = c[0]
  ci[1] += 2.5
  c
end
def tail(m, p)
  c = Array.new(m) { Array.new(p, 0.0) }
  ci = c[0]
  ci[1] += 2.5
  c
end
def outer_next(n) = Array.new(n) { Array.new(2, 0.0) }
def caller_next(n) = Array.new(n) { Array.new(2, 0.0) }
def skipped(m, p)
  c = Array.new(m) { Array.new(p, 0.0) }
  ci = c[0]
  ci[1] += 2.5
  c
end
def inner_next(m, p)
  c = Array.new(m) { Array.new(p, 0.0) }
  ci = c[0]
  ci[1] += 2.5
  c
end
def stored(m, p)
  c = Array.new(m) { Array.new(p, 0.0) }
  ci = c[0]
  ci[1] += 2.5
  c
end
def kept(m, p)
  c = Array.new(m) { Array.new(p, 0.0) }
  ci = c[0]
  ci[1] += 2.5
  c
end
def answered(m, p)
  c = Array.new(m) { Array.new(p, 0.0) }
  ci = c[0]
  ci[1] += 2.5
  c
end
def printed(m, p)
  c = Array.new(m) { Array.new(p, 0.0) }
  ci = c[0]
  ci[1] += 2.5
  c
end

# a local write as the last statement of a block whose answers the program's own method throws away: the table stays one
# of Float rows (each shape has a builder of its own, as one boxed use boxes the builder for all)
def bench(n) = yield
bench(2) { c = plain(3, 4) }

def times_of(n)
  i = 0
  n.times { |k| i += k; yield k }
  i
ensure
  puts "done"
end
p(times_of(3) { |k| c = timed(2, k + 2); p c[0] if k == 1 })

def inner = yield
def around(n)
  inner { yield }
  n
end
p(around(1) { c = nested(2, 2) })

t = nil
bench(1) { t = outer_local(2, 3) }
t[1][0] = 4.0
p t

# what the C builds for its reader keeps the general Array: a literal, an arm of an `if`
M = Mutex.new
rows = nil
M.synchronize { rows = [[1, 2], [3, 4]] }
p rows[1][0]
M.synchronize { if ARGV.empty? then c = branched(2, 2) else [] end }
M.synchronize { if ARGV.empty? then c = (0..1).map { |i| [i, 2] } else [] end }
zeros = nil
Thread.new { zeros = Array.new(2) { Array.new(2, 0.0) } }.join
p zeros
def pick(x)
  c = x ? [[1, 2]] : [[3, 4]]
end
pick(true)
def maybe(x) = x ? yield : 5
def skipping(x)
  maybe(x) { next [] if ARGV.empty?; c = skipped(2, 2) }
end
skipping(true)
# (the `next []` in an outer block, and in the block that calls the method the write ends)
class Outer
  def either(x)
    x ? yield : 5
  end
  def run(x)
    either(x) { next [] if x; M.synchronize { c = outer_next(2) } }
  end
end
Outer.new.run(true)
Outer.new.run(false)
class Caller
  def either(x)
    x ? yield : 5
  end
  def fill
    c = caller_next(2)
  end
  def run(x)
    either(x) { next [] if x; fill }
  end
end
Caller.new.run(true)
Caller.new.run(false)
bench(1) { [1, 2].each { |i| next i if i == 1 }; c = inner_next(2, 2) }
def each_once
  r = yield
  r
  nil
end
one = nil
each_once { one = [[1, 2]] }
p one[0][1]

def run
  c = tail(2, 2)
end
run

# the write's value is read: a global holds it, the yield's answer is read
def read(n) = yield
read(1) { $g = (c = stored(2, 2)) }
p $g

def keep
  r = yield
  p r
end
keep { c = kept(2, 2) }

p read(1) { c = answered(2, 2) }

def show = p(yield)
show { c = printed(2, 2) }
