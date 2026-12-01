# builtins/numeric.rb loads when a program subclasses Numeric, and its
# Numeric#round / #floor / #ceil / #truncate answer through to_f. A boxed
# Integer or Float took that Numeric arm even for a name it defines itself:
# `1.round(1)` gave 1.0 (ruby/matrix's Matrix::Scalar < Numeric, then
# Matrix#round). Integer's and Float's own methods answer now.
class Num < Numeric
  def initialize(v) = @v = v
  def to_f = @v.to_f
end
a = [1, 2.5, Num.new(3)]
a.each { |e| p e.round(1) }
a.each { |e| p e.round }
a.each { |e| p e.floor(1) }
a.each { |e| p e.ceil(-1) }
a.each { |e| p e.truncate(1) }
p a[0].zero?
p a[1].integer?
