class Stopper < Data.define(:x)
  include Enumerable
  def each
    yield [:z, 9]
    raise "each went past the break"
  end
  def bare = to_h { break :done }
  def explicit = self.to_h { break :explicit }
  def pairs = to_h { |k, v| [v, k] }
end

p Stopper.new(1).bare
p Stopper.new(1).explicit
begin
  p Stopper.new(1).pairs
rescue RuntimeError => e
  p e.message
end

class ThreeNoGo < Data.define(:x)
  include Enumerable
  def each
    yield [:a, 1]
    yield [:b, 2]
  end
  def bare_break = to_h { |k, v| break [k, v] if v == 2; [k, v] }
end
p ThreeNoGo.new(1).bare_break

class Odd < Data.define(:x)
  include Enumerable
  def each
    yield 1
    yield 2
  end
  def go = to_h { |v| [v, v * 10] }
  def bad = to_h { |v| [v, 1, 2] }
  def nonarray = to_h { |v| v }
end
p Odd.new(1).go
begin
  Odd.new(1).bad
rescue ArgumentError => e
  p [e.class, e.message]
end
begin
  Odd.new(1).nonarray
rescue TypeError => e
  p [e.class, e.message]
end
