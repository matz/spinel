# the methods of Numeric on an object of a subclass
class N < Numeric
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = v <=> (o.is_a?(N) ? o.v : o)
  def coerce(o) = [N.new(o), self]
  def -(o) = N.new(v - (o.is_a?(N) ? o.v : o))
  def +(o) = N.new(v + (o.is_a?(N) ? o.v : o))
  def *(o) = N.new(v * (o.is_a?(N) ? o.v : o))
  def /(o) = N.new(v / (o.is_a?(N) ? o.v : o))
  def div(o) = v.div(o)
  def %(o) = N.new(v % o)
  def floor = v.floor
  def inspect = "N#{v}"
end
n = N.new(5); z = N.new(0)
%i[zero? nonzero? positive? negative? integer? real? real finite? infinite? -@ +@ abs magnitude abs2 to_int imaginary conj arg polar rect dup clone frozen? hash].each do |m|
  r = [n, z].map { |x| x.public_send(m) } rescue r = [$!.class, $!.message]
  puts "#{m} #{m == :hash ? 0 : r.inspect}"
end
p n == 5, z == 0, n > 3, n.between?(1, 9), n.clamp(1, 3), 3 + n, 7 - n, n.eql?(n), n.coerce(2), 2 < n, n.remainder(3), n.divmod(2)
p N.new(-3).negative?, N.new(-3).abs, 0 == z
p n.respond_to?(:zero?), n.respond_to?(:abs), N.new(7).remainder(-3), N.new(-7).divmod(2)

# positive? is the value of >, negative? a Boolean, and div checks for 0 first
class RawOrder < Numeric
  def >(other) = 0
  def <(other) = :lt
  def /(other)
    7.9
  end
end
p RawOrder.new.positive?, RawOrder.new.negative?, RawOrder.new.div(2)
[0, 0.0].each do |zero|
  RawOrder.new.div(zero)
rescue ZeroDivisionError => e
  p e.message
end
