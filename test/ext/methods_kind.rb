# --ext-class fixture: methods that a host calls through a forwarder, whose
# parameters a signature declares (methods_kind_sig). An argument of another
# kind is a TypeError (methods_kind_host.c), not a value read through the
# declared one.
class ExtKind
  def sym(x, o = 1) = [x, o]
  def cls(x, o = 1) = [x, o]
  def time(x, o = 1) = [x.class, o]
  def key(x:) = [x]
  def text(x: "q") = [x]
  def list(x:) = [x]
end
