# spinel: reject-unsupported: `undef` with a dynamic interpolated symbol name is not supported by AOT compilation
# Redefining Integer#to_s through a constant alias prevents folding in undef.
I = Integer
class I
  def to_s = "gone"
end

class R
  def gone = :yes
  undef :"#{1}"
end

p R.new.respond_to?(:gone)
