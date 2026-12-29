# spinel: reject-unsupported: `undef` with a dynamic interpolated symbol name is not supported by AOT compilation
# A top-level constant shadowed by an included module is not folded in undef.
E = "top"
class R
  include Math
  def top = :top
  undef :"#{E}"
end
p R.new.top
