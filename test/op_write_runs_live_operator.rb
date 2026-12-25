# `x op= v` calls the op that x's class has where it runs, as `x = x op v` does.
class V
  attr_reader :n
  def initialize(n) = @n = n
end

def bump(x) = (x += 1; x.n)

begin
  bump(V.new(1))
rescue NoMethodError => e
  puts e.message
end

class V
  def +(o) = V.new(@n + 1)
end

class Holder
  attr_accessor :v
  @side = V.new(1)
  @side += 1
  @@all = V.new(5)
  @@all += 1
  def initialize(v) = @v = v
  def add(o) = @v += o
  def self.side = @side
  def self.all = @@all += 1
end

x = V.new(1)
x += 1
@iv = V.new(1)
@iv += 1
$gv = V.new(1)
$gv += 1
h = Holder.new(V.new(1))
h.add(1)
h.v += 1
2.times { x += 1 }
p x.n, @iv.n, $gv.n, h.v.n, bump(V.new(1))
p Holder.side.n, Holder.all.n
p Holder.new(1).add(2), Holder.new("a").add("b"), Holder.new([1]).add([2])
[Holder.new(V.new(1)), Holder.new(3)].each do |o|
  o.instance_eval { @v += 1 }
  p o.v.is_a?(V) ? o.v.n : o.v
end

class V
  def +(o) = V.new(@n + 100)
end

x += 1
@iv += 1
$gv += 1
h.add(1)
h.v += 1
p x.n, @iv.n, $gv.n, h.v.n, bump(V.new(1))

# the receiver is read before the operand runs
y = V.new(1)
y += (y = V.new(50); 1)
p y.n

class Closed
  private def +(o) = Closed.new
end
z = Closed.new
begin
  z += 1
rescue NoMethodError => e
  puts e.message
end
p z.class

class V
  undef_method :+
end
begin
  @iv += 1
rescue NoMethodError => e
  puts e.message
end

class Bare; end
b = Bare.new
begin
  b -= 1
rescue NoMethodError => e
  puts e.message
end
