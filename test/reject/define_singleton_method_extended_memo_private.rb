# A define_singleton_method that replaces the module method it stands in,
# where the module method is private: the method the block makes is public,
# which the copy's visibility does not follow, so it is refused at compile
# time.
module M
  private def memo
    x = []
    define_singleton_method(:memo) { x }
    x
  end
end
class A; extend M; end
A.send(:memo) << 1
p A.memo
