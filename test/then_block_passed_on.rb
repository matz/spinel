# A block handed on to then or tap (`k.then(&b)`), where some class of the program has its own method of the name:
# its instances run that one, every other value Kernel's.
class Own
  def then(&b) = [:own_then, b.call(1)]
  def tap(&b) = [:own_tap, b.call(2)]
end

class Below < Own; end

class Gone < Own
  undef then
end

module Mixed
  def then(&b) = [:mixed, b.call(3)]
end

class WithMixed
  include Mixed
end

class OnClass
  def self.then(&b) = [:on_class, b.call(4)]
end

class Integer
  def yield_self(&b) = [:integer, b.call(self + 1)]
end

class Plain; end

def fw(k, &b) = k.then(&b)
def anon(k, &) = k.then(&)
def ft(k, &b) = k.tap(&b)
def fy(k, &b) = k.yield_self(&b)

p fw(Own.new) { |x| [x] }, fw(Below.new) { |x| [x] }, fw(WithMixed.new) { |x| [x] }
p fw(3) { |x| [x] }, fw("s") { |x| x * 2 }, fw(nil) { |x| x.inspect }, fw([1, 2]) { |a, b| [b, a] }
p fw(Plain.new) { |x| x.class }, fw(OnClass) { |x| [x] }, fw(Plain) { |x| [x] }
p anon(Own.new) { |x| [x] }, anon(2.5) { |x| [x] }
p ft(Own.new) { |x| p x }, ft(:sym) { |x| p x }
p fy(7) { |x| [x] }, fy("t") { |x| [x] }

begin
  fw(Gone.new) { |x| [x] }
rescue NoMethodError => e
  puts e.message
end

# no block at all: an Enumerator of the one value
p fw(5).next, fw("e").class

# a callable that may be nil, a Symbol, a lambda and a Method
pr = ARGV.size > 5 ? nil : proc { |x| [x, :proc] }
p fw(Own.new, &pr), fw(8, &pr), fy(8, &pr), fy("u", &pr)
p [6, nil, Own.new].map { |k| k.then(&:to_s) }.first(2)
def held(k, l) = k&.then(&l)
p held(9, ->(x) { x + 1 }), held(nil, pr), held(Own.new, 5.method(:+)), held(4, 5.method(:+))

# the block's own jumps
def out(k)
  fw(k) { |x| return [:returned, x] if x == 3; [x] }
end
p out(3), out(4), out(Own.new)
p(fw(3) { |_| break :broken })
