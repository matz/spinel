# min(n) and max(n) with a block argument that is any expression, and the
# errors of one that is no comparator
def c(x, y) = y <=> x
def list = [3, 1, 2]
def say(s, v) = (puts s; v)

class Cmp
  def self.len(a, b) = a.size <=> b.size
  def initialize = @pr = proc { |a, b| b <=> a }
  def pr = @pr
  def by_ivar = [3, 1, 2].min(2, &@pr)
  def by_reader = [3, 1, 2].max(2, &pr)
end

p [3, 1, 2].min(2, &method(:c))
p [3, 1, 2].max(2, &method(:c))
p (1..4).min(2, &method(:c))
p({ a: 3, b: 1 }.max(1, &method(:c)))
p %w[aaa b cc].min(2, &Cmp.method(:len))
p Cmp.new.by_ivar, Cmp.new.by_reader

h = { r: proc { |a, b| b <=> a } }
p list.min(2, &h[:r])
p list.min(2, &h[:none])
p list.min(2, &(list.empty? ? nil : h[:r]))
p list.min(2, &->(a, b) { b <=> a })
p say("receiver", list).min(say("count", 2), &say("block", method(:c)))

none = list.empty? ? list : nil
p none&.min(2, &method(:c))
p list.min(0, &method(:c)), list.min(nil, &method(:c))
begin
  list.min(-1, &method(:c))
rescue ArgumentError => e
  p e.message
end

def t
  p yield
rescue TypeError, ArgumentError => e
  puts "#{e.class}: #{e.message}"
end
five = [5][list.size - 3]
t { list.min(2, &five) }
t { list.min(2, &list.size) }
t { list.sort(&five) }
t { list.minmax(&"a") }
by = { 3 => 1, 1 => 2, 2 => 3 }
t { [3, 1, 2].sort(&by) }
t { list.min(&by) }
t { list.max(2, &by) }
t { [3, 1, 2].inject(&by) }
t { [3].sort(&by) }
t { [3, 1, 2].sort_by(&by) }
