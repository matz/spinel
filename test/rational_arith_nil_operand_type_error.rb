# An Integer ivar an allocated object leaves unset is nil: as the operand
# of a Rational's arithmetic it raises the TypeError of CRuby's coerce at
# run time, and a set one adds as an Integer
class K
  def initialize = @n = 3
  def plus = Rational(1, 2) + @n
  def times = Rational(1, 2) * @n
  def acc
    r = Rational(1, 4)
    r += @n
    r
  end
end
o = K.allocate
%i[plus times acc].each do |m|
  begin
    p o.public_send(m)
  rescue TypeError => e
    p [e.class, e.message]
  end
end
q = K.new
p q.plus, q.times, q.acc
