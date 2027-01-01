# The Proc a lazy chain's stage is handed is the one held when the chain is
# built, takes an item's index beside it, and may be a Symbol at run time.
def make(n) = proc { |x| x + n }
l = nil
i = 0
while i < 2
  f = make((i + 1) * 10)
  l = [1].lazy.map(&f) if i == 0
  i += 1
end
p l.first
r = []
3.times { |j| g = make(j); r << [1, 2].lazy.map(&g).first(1) }
[5, 6].each { |j| g = make(j); k = [1].lazy.map(&g); r << k.to_a }
p r

pair = proc { |x, n| [x, n] }
sum = ->(x, n) { x + n }
p [10, 20].lazy.with_index.map(&pair).to_a, [10, 20].lazy.each_with_index.map(&sum).first(1)
p [3, 4].lazy.with_index.select(&proc { |_, n| n > 0 }).to_a, [3, 4].lazy.with_index.take_while(&proc { |_, n| n < 1 }).to_a
p [3, 4].lazy.with_index.flat_map(&pair).to_a
begin
  p [3].lazy.with_index.map(&->(x) { x }).to_a
rescue ArgumentError => e
  puts e.message
end

def pick(k) = k == 0 ? :succ : k == 1 ? proc { |x| x * 3 } : 5.method(:+)
3.times { |k| b = pick(k); p [1, 2].lazy.map(&b).first(2) }
c = pick(ARGV.size)
m = (1..).lazy.map(&c).select(&:even?)
c = pick(1)
p m.first(2), c.call(2)

# an instance variable read as the chain is built, over a source with no effect
class Scale
  def initialize = @by = proc { |v| v + 1 }
  def go
    a = [1, 2, 3].lazy.map(&@by)
    @by = proc { |v| -v }
    [a.to_a, [1, 2, 3].lazy.map(&@by).to_a]
  end
end
p Scale.new.go

# a block argument of the source's is no stage's, and another name's nil is not this one's
def items(&b) = [1, 2].map(&b)
ten = proc { |x| x + 10 }
u = items(&ten).lazy.map { |x| x + 1 }
p u.to_a, u.first
vsvjmzsjzyz = nil
vawrvmzehpn = proc { |x| x * 2 }
v = [1, 2].lazy.map(&vawrvmzehpn)
p vsvjmzsjzyz, v.to_a
