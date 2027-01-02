# tally takes a Hash, or an object with to_hash, and raises for anything else
def try
  p yield
rescue TypeError, FrozenError => e
  puts "#{e.class}: #{e.message}"
end
class Conv
  def initialize(h) = @h = h
  def to_hash = @h
end
class Walk
  include Enumerable
  def each
    yield 1
    yield 2
    yield 1
  end
end
h = {1 => 1}
try { [1, 1].tally(h) }
p h
k = {2 => 5}
try { [1, 2].tally(Conv.new(k)) }
p k
try { Walk.new.tally({1 => 3}) }
try { [1, 1].tally([0, 1]) }
try { [1, 1].tally(3) }
try { [1, 1].tally("x") }
try { Walk.new.tally([0, 1]) }
try { (1..2).tally(:a) }
try { [1, 1].tally({1 => "x"}) }
try { [1].tally({1 => 1}.freeze) }
try { [1].tally(false) }
try { [1].tally(true) }
try { [1].tally({1 => nil}) }
try { Walk.new.tally(Conv.new({1 => 1})) }
try { %w[a b a].tally }
try { Walk.new.tally }
try { {a: 1}.tally({[:a, 1] => 4}) }
class Bad
  def to_hash = 1
end
try { [1].tally(Bad.new) }
