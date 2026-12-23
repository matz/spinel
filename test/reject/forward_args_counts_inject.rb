# super(...) into Array#inject with differing counts: refused.
# spinel: reject-unsupported: unsupported expression
class K < Array
  def inject(...) = super(...)
end
k = K.new
k.push(1, 2)
p k.inject(:+), k.inject(10, :+), k.inject { |a, b| a * b }
