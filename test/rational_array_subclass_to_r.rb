class Own < Array
  def to_r = Rational(3, 4)
end
p Rational(Own.new)
