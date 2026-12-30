# spinel: reject-unsupported: `undef` with a dynamic interpolated symbol name is not supported by AOT compilation
# A forwarding send(...) can call const_set, so undef leaves the enclosing constant unfolded.
PFX = "top"
class R
  def self.trick(...)
    send(...)
  end
  trick(:const_set, :PFX, "inner")
  def top = :top
  def inner = :inner
  undef :"#{PFX}"
end
