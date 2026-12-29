# spinel: reject-unsupported: `undef` with a dynamic interpolated symbol name is not supported by AOT compilation
# Redefining Array#to_s prevents folding array interpolation in undef.
class Array
  def to_s = "gone"
end

class R
  def gone = :yes
  undef :"#{[1]}"
end

p R.new.respond_to?(:gone)
