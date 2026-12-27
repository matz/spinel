# a prepended module's module function stands in front of the visibility
# the class gave an inherited method of the name
class P
  def pub = "P#pub"
  private def priv = "P#priv"
end
module M
  def priv = "M#priv"
  def pub = "M#pub"
  module_function :priv, :pub
  public :pub
end
class C < P
  public :priv
  private :pub
  prepend M
end
# the word after the prepend
class D < P
  prepend M
  public :priv
  private :pub
end
# another module in front
module N
  def priv = "N#priv"
end
class E < P
  private :pub
  prepend M
  prepend N
end

def show(o, k)
  p k.method_defined?(:priv), k.private_method_defined?(:priv), o.respond_to?(:priv)
  p k.method_defined?(:pub), k.private_method_defined?(:pub), o.respond_to?(:pub)
end
show(C.new, C)
show(D.new, D)
show(E.new, E)
p((C.new.priv rescue $!.class), C.new.pub, C.new.send(:priv))
p((D.new.priv rescue $!.class), D.new.pub, D.new.send(:priv))
p E.new.priv, E.new.pub
p C.method_defined?(:priv), D.method_defined?(:priv), E.method_defined?(:priv), C.new.respond_to?(:pub)
