# A builtin class the program reopens is still built by its own `new`: what the
# block or the fill value gives is an element of the new container, so a call
# on an element reaches its class's method.
class Array
  def second = self[1]
end
class Hash
  def zz = size
end
class Cell
  attr_reader :n
  def initialize(n = 0) = @n = n
  def tick = @n += 1
end
def grid(w, h) = Array.new(h) { Array.new(w) { Cell.new } }
def step(cells) = cells.each { |row| row.each(&:tick) }
k = [nil, 1][ARGV.size]
g = grid(2, k || 2)
step(g)
p g.map { |row| row.map(&:n) }
p g.second.second.tick

class Fill
  def tick = :fill
end
def fill(n) = Array.new(n, Fill.new)
fill(k || 2).each { |f| p f.tick }

class Dflt
  def tick = :dflt
end
def dflt(x) = Hash.new(x)
p dflt(k || Dflt.new)[:a].tick

class Made
  def tick = :made
end
def made = Hash.new { |h, key| h[key] = Made.new }
h = made
p h[k || :b].tick
p h.zz
h.each_value { |v| p v.tick }

class Late
  def tick = :late
end
def by_value(c, n) = c.new(n) { Late.new }
by_value(k ? String : Array, 2).each { |v| p v.tick }
