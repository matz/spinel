# A define_singleton_method that replaces the module method it stands in,
# where the program makes classes at run time under a class that extends
# the module: each of them keeps its own environment in CRuby, which the
# classes of one site would share, so it is refused at compile time.
module M
  def memo
    x = []
    define_singleton_method(:memo) { x }
    x
  end
end
class A; extend M; end
def make = Class.new(A)
a = make
b = make
a.memo << 1
b.memo << 2
p a.memo, b.memo, A.memo
