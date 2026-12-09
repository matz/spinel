# A define_singleton_method that replaces the module method it stands in,
# where the block calls super: CRuby starts it past the class's singleton, at
# the module's method, so it is refused at compile time.
module M
  def memo
    x = 1
    define_singleton_method(:memo) { x + super() }
    10
  end
end
class A; extend M; end
p A.memo, A.memo
