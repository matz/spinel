# Boxing the divisor can collect the box of the receiver.
class Complex
  def fdiv(other)
    p self, self.real.class, other
    7.0
  end
end

p 2.fdiv(Complex(1, 2))
