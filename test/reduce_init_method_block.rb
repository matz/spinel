# reduce and inject with an initial value and a Method as the block
def add(x, y) = x + y
def pair(x, y) = [x, y]
def last(x, y) = x + y.last

p (1..3).reduce(9, &method(:add))
p (1..3).inject(9, &method(:pair))
p [1, 2, 3].reduce(9, &method(:add))
p({ a: 1, b: 2 }.reduce(9, &method(:last)))
m = method(:pair)
p (1..3).inject(9, &m)
boxed = [[3, 1], 5][ARGV.size]
p boxed.reduce(9, &method(:add))
p boxed.inject(9, &m)
