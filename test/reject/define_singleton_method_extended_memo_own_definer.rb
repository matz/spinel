# A define_singleton_method that replaces the module method it stands in,
# where the program defines its own define_singleton_method: the run would
# call it, which the stored environment does not, so it is refused at
# compile time.
module M
  def define_singleton_method(name, &b)
    p :custom
    super
  end
  def memo
    x = {}
    define_singleton_method(:memo) { x }
    x
  end
end
class A; extend M; end
p A.memo, A.memo
