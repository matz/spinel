# A define_singleton_method that replaces the module method it stands in,
# where the program removes the method it defines: the class would answer
# the module method again, which the stored environment outlives, so it is
# refused at compile time.
module M
  def memo
    x = []
    define_singleton_method(:memo) { x }
    x
  end
end
class B; extend M; end
first = B.memo
p first.equal?(B.memo)
class << B; remove_method :memo; end
p first.equal?(B.memo)
