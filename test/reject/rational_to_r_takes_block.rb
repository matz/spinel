# spinel: reject-unsupported: Kernel#Rational of an object whose #to_r takes a block
# ... where the #to_r is spliced at its call sites (block_given?), so the conversion has no function of it to call.
class R
  def to_r = block_given? ? 1r : 2r
end
p Rational(R.new)
