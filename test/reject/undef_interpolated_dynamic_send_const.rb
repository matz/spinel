# spinel: reject-unsupported: `undef` with a dynamic interpolated symbol name is not supported by AOT compilation
# A dynamic send with arguments can call const_set, so undef leaves the enclosing constant unfolded.
PFX = "top"
class R
  def self.trick(k, v)
    m = :const_set
    send(m, k, v)
  end
  trick(:PFX, "inner")
  def top = :top
  def inner = :inner
  undef :"#{PFX}"
end
