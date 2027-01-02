# tally's Hash is read and written past its class's own methods, and a count in it is an Integer of at least 0
def try
  p yield
rescue TypeError, NoMethodError => e
  puts "#{e.class}: #{e.message}"
end
class Sub < Hash
  def []=(k, v)
    super(k, v * 10)
  end
  def fetch(*) = 100
end
class Conv
  def initialize(h) = @h = h
  def to_hash = @h
end
s = Sub.new
s.store(1, 2)
try { [1, 1, 3].tally(s) }
try { [1, 1].tally(Conv.new(Sub.new)) }
try { [1].tally({1 => -2}) }
try { [1].tally({2 => -2}) }
b = BasicObject.new
try { [1].tally(b) }
try { [1].tally({1 => b}) }
h = {1 => 1, 2 => "x"}
try { [1, 2].tally(h) }
p h
class Lazy < Hash
  def update(*) = self
end
try { [1, 1].tally(Lazy.new) }
s = Sub.new
s.store(1, 1)
s.store(2, "x")
try { [1, 2].tally(s) }
p s
def count(e, h) = e.tally(h)
p count([4], Sub.new), count(4..5, {4 => 1})
# by a name the run makes
m = ARGV.empty? ? :tally : :to_a
p [1].send(m, Sub.new), (4..5).send(m, Sub.new)
