# A method defined on BasicObject is reached from a builtin value, typed or boxed, as one defined on Object is.
class BasicObject
  def zz(a, b = 2, *c, k: 3) = [a, b, c, k]
  def me = self
  def each_twice
    yield self
    yield self
  end
  def fmt(n) = ::Kernel.format("%03d", n)
  alias yy zz

  private

  def hidden = 1
  def later = 2

  public

  def shown = hidden + 1
  public :later
end

class Pt; end
class Bare < BasicObject; end
class Own
  def zz(*) = "own"
end

p 5.zz(1), 1.5.zz(1, 5), "a".zz(1, 5, 6, k: 7), :a.zz(1), nil.zz(1), true.zz(1), [1].zz(1), { a: 1 }.zz(1)
p (1..2).zz(1), 3r.zz(1), 2i.zz(1), /a/.zz(1), proc { 1 }.zz(1), String.zz(1), Kernel.zz(1), Pt.new.zz(1), zz(1)
p Bare.new.zz(1), Own.new.zz(1)
p [5, "a", nil, 2.5, :b, [1], Own.new].map { |x| x.zz(0) }
p 5.yy(1), "a".fmt(7), 5.me + 1, "a".me.upcase
p 5.send(:zz, 9), "a".respond_to?(:zz), 5.method(:zz).call(4)

n = 0
5.each_twice { |x| n += x }
p n
3r.each_twice { |x| n += x }
p n
RuntimeError.new("e").each_twice { |x| puts x.message }
proc { 4 }.each_twice { |x| p x.call }

p 5.shown, "a".shown, 5.later, 5.send(:hidden)
[5, "a", nil, [1], 3r, proc { 1 }].each do |x|
  begin
    p x.hidden
  rescue NoMethodError => e
    puts e.class
  end
end
begin
  5.hidden
rescue NoMethodError => e
  puts e.message
end
