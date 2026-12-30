# spinel: reject-unsupported: `undef` with a dynamic interpolated symbol name is not supported by AOT compilation
# Redefining Integer#to_s via define_method on a constant alias prevents folding in undef.
I = Integer
I.define_method(:to_s) { "gone" }

class R
  def gone = :yes
  undef :"#{1}"
end

p R.new.respond_to?(:gone)
