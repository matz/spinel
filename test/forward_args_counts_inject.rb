# super(...) into Array#inject passes the arguments and the block each call gave.
class K < Array
  def inject(...) = super(...)
end
k = K.new
k.push(1, 2)
p k.inject(:+), k.inject(10, :+), k.inject { |a, b| a * b }
