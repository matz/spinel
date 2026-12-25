# spinel: int64
# Rational#divmod by an object whose product is a plain number: the modulo
# is the Rational less that number, a small or a big one.
class Part
  def initialize(v, product) = (@v = v; @product = product)
  def coerce(o) = [o, @v]
  def ==(o) = @v == o
  def *(_) = @product
end

[2, 1.5, 3r, 1/3r, 2**70, Complex(1, 2), 2**62].each do |product|
  p 7r.divmod(Part.new(2, product))
end
["a", nil].each do |product|
  begin
    7r.divmod(Part.new(2, product))
  rescue TypeError => e
    puts e.message
  end
end
