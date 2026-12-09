# A define_singleton_method block that closes over the locals of a class
# method a subclass may run keeps an environment per class. It is refused
# where the program removes the method it defines: the subclass's own would
# be gone, and its call has to find the superclass's with that environment.
class Base
  def self.mk(v)
    define_singleton_method(:g) { v }
    nil
  end
  def self.drop
    class << self; remove_method :g; end
    nil
  end
end
class A < Base; end
class B < A; end
A.mk(1)
B.mk(2)
B.drop
p B.g
