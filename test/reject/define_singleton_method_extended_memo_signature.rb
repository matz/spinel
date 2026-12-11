# A define_singleton_method that replaces the module method it stands in,
# where a signature declares the method's return: the copy's return has to
# hold the block's value boxed, so it is refused at compile time.
module M
  #: () -> Integer
  def memo
    x = 2
    define_singleton_method(:memo) { x }
    1
  end
end
class A; extend M; end
p A.memo, A.memo
