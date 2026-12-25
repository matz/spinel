# The methods of Numeric that convert an object of a subclass to a Float or a Rational, and its step
class Half < Numeric
  attr_reader :v
  def initialize(v) = @v = v
  def to_f = @v.to_f
  def to_r = @v.to_r
  def coerce(o) = [Half.new(o), self]
  def raw(o) = o.is_a?(Half) ? o.v : o
  def +(o) = Half.new(@v + raw(o))
  def -(o) = Half.new(@v - raw(o))
  def *(o) = Half.new(@v * raw(o))
  def <=>(o) = @v <=> raw(o)
  def inspect = "H(#{@v})"
end
class Bare < Numeric; end
class Odd < Numeric; def to_f = 3; def to_r = 1; end
class Mine < Half; def ceil(*) = [:mine, super]; undef_method :floor; end
def try
  p yield
rescue StandardError => e
  puts "#{e.class}: #{e.message}"
end
[Half.new(5), Half.new(-2.5), Half.new(7/3r), Bare.new, Odd.new, Mine.new(1.5)].each do |n|
  %i[numerator denominator floor ceil round truncate].each { |m| try { n.public_send(m) } }
  try { n.ceil }
  try { n.floor(1) }
  try { n.round(1) }
  try { n.round(half: :even) }
  try { n.truncate(-1) }
  try { n.ceil(1, 2) }
  try { n.numerator(1) }
  try { n.fdiv }
  [2, 2.0, 1/2r, 0, nil].each { |x| try { n.fdiv(x) }; try { n.quo(x) } }
  try { [n].map(&:round) }
  p n.method(:round).owner, n.respond_to?(:step), n.respond_to?(:floor)
end
h = Half.new(1)
try { a = []; h.step(4) { |x| a << x }; a }
try { a = []; h.step(4, 2) { |x| a << x }; a }
try { a = []; Half.new(4).step(1, -1) { |x| a << x }; a }
try { a = []; h.step(by: 2, to: 5) { |x| a << x }; a }
try { a = []; h.step(2.0, 0.5) { |x| a << x }; a }
try { a = []; h.step(by: 2) { |x| a << x; break a if a.size == 3 } }
try { h.step(4, 0) { } }
try { h.step(4, "a") { } }
try { h.step(1, 2, 3) { } }
try { h.step(2) { } }
try { Bare.new.step(by: 1) { } }
# step goes on by the + of the object, up to its own > or down to its own <
class Up < Numeric
  attr_reader :v
  def initialize(v) = @v = v
  def raw(o) = o.is_a?(Up) ? o.v : o
  def +(o) = self.class.new(@v + raw(o))
  def >(o) = @v > raw(o)
  def <(o) = @v < raw(o)
end
class Far < Up; def <=>(o) = @v <=> raw(o); def >(o) = @v > 5; def <(o) = @v < -1; end
class None < Up; def >(o) = nil; def <(o) = nil; end
class Bad < Up; def >(o) = raise("gt"); def <(o) = raise("lt"); end
class One < Up; def >(o) = 1; end
[Up, Far, None, Bad, One].each do |k|
  [[1, 3], [1, 3, 2], [3, 1, -1], [1, 3, -1], [1, 3, k.new(1)], [3, 1, k.new(-1)], [1, k.new(3)], [1, "3"], [1, 3, 0]].each do |from, *args|
    r = []
    begin
      k.new(from).step(*args) { |x| r << x.v; break if r.size > 6 }
    rescue StandardError => e
      r << e.class << e.message
    end
    p r
  end
  r = []
  k.new(5).step(by: -2, to: 1) { |x| r << x.v; break if r.size > 6 } rescue r << $!.message
  k.new(1).step(to: 2) { |x| r << x.v; break if r.size > 6 } rescue r << $!.message
  p r
end
[[1, 3], [3, 1, -1], [1, 2.0, 0.5], [1.5, 3], [2**64, 2**64 + 2], [1, Float::INFINITY]].each do |from, *args|
  r = []
  from.step(*args) { |x| r << x; break if r.size > 4 }
  p r
end
