# spinel: reject-unsupported: Kernel#Complex of an object whose #to_c is an attribute reader
# ... CRuby calls the reader; the conversion bridge calls only a method of the class's own.
class R
  attr_reader :to_c
  def initialize = @to_c = Complex(3, 4)
end
p Complex(R.new)
