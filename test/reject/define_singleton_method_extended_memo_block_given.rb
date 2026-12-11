# A define_singleton_method that replaces the module method it stands in,
# where the method asks block_given?: its copy is defined from the start, so
# it is refused at compile time.
module M
  def memo
    x = block_given?
    define_singleton_method(:memo) { x }
    x
  end
end
class A; extend M; end
p(A.memo {}, A.memo)
