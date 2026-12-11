# A define_singleton_method that replaces the module method it stands in,
# where the class defines singleton_method_added: the run would call it,
# which the stored environment does not, so it is refused at compile time.
module M
  def memo
    x = {}
    define_singleton_method(:memo) { x }
    x
  end
end
class A
  extend M
  def self.singleton_method_added(n) = p([:added, n])
end
p A.memo, A.memo
