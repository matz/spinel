# A define_singleton_method that replaces the module method it stands in,
# where the class makes the extended method private: the method the block
# makes is public, which the copy's visibility does not follow, so it is
# refused at compile time.
module M
  def memo
    x = []
    define_singleton_method(:memo) { x }
    x
  end
end
class A
  extend M
  private_class_method :memo
end
A.send(:memo) << 1
p A.memo
