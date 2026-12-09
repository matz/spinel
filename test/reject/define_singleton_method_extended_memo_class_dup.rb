# A define_singleton_method that replaces the module method it stands in,
# where the program copies a class that extends the module: the copy keeps
# its own environment in CRuby, which nothing tells apart from the
# original's, so it is refused at compile time.
module M
  def memo
    x = []
    define_singleton_method(:memo) { x }
    x
  end
end
class A; extend M; end
B = A.dup
A.memo << 1
B.memo << 2
p A.memo, B.memo
