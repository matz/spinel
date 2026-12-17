# A bare visibility word whose value a statement of a class body reads
# sets the default for the defs after it, also in a lambda.
l = -> { class SecK; x = private; def p1 = :priv; end; nil }
l.call
p((SecK.new.p1 rescue $!.class))
l2 = -> { class SecL; [(private)]; def p1 = :priv; end; nil }
l2.call
p((SecL.new.p1 rescue $!.class))
class SecM
  private
  y = [1, (public)]
  p y
  def m1 = :pub
  z = (protected)
  p z
  def m2 = :prot
end
p SecM.new.m1
p((SecM.new.m2 rescue $!.class))
def run = yield
run { class SecN; x = private; def p1 = :priv; end }
p((SecN.new.p1 rescue $!.class))
pr = proc { class SecO; private; w = (public); def p2 = :pub; end }
pr.call
p SecO.new.p2
module SecMod
  v = module_function
  def mf = :mf
end
p SecMod.mf
