# A define_singleton_method that replaces the module method it stands in,
# where the program lists a class's own methods: methods(false) leaves out
# the extend's copy and holds the name once the run defines it, so it is
# refused at compile time.
module M
  def memo
    x = {}
    define_singleton_method(:memo) { x }
    x
  end
end
class A; extend M; end
p A.methods(false).include?(:memo)
A.memo
p A.methods(false).include?(:memo)
