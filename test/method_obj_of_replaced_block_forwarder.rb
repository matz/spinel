def x = nil
def twice(a) = nil
def maybe = nil
def fwd(v, &) = twice(v, &)
g = method(:maybe)
f = method(:fwd)
p x { |v| ARGV.each { def fwd(a) = 0 }; v }
p f.call(3)

def tw(a) = yield(a) * 2
def go(v, &b) = tw(v, &b)
m1 = method(:go)
p m1.call(4) { |z| z + 1 }
def go(v) = yield(v) - 1
m2 = method(:go)
p m1.call(4) { |z| z + 1 }
p m2.call(4) { |z| z + 1 }
p go(10) { |z| z }
