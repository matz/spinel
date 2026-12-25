# A public_send in a class method of a name the class makes protected or
# private reaches the class's method_missing, bare or on self, as it does
# from outside.
class K
  def self.saved(x) = x
  def self.hid(x) = x
  class << self
    protected :saved
    private :hid
    def method_missing(*args) = [:mm, *args]
    def run = public_send(:saved, 7)
    def explicit = self.public_send(:saved, 8)
    def run2 = public_send(:hid, 9)
    def plain = saved(10)
  end
end
p K.run
p K.explicit
p K.run2
p K.plain
p K.public_send(:saved, 11)
p K.public_send(:hid, 12)

class J
  def self.saved(x) = x
  class << self
    protected :saved
    def run = public_send(:saved, 13)
  end
end
p((J.run rescue :no_hook))

class Sub < K
  def self.saved(x) = [:sub, x]
end
p Sub.run

Row = Struct.new(:x)
class << Row
  def saved(*a, **k, &b) = new(*a, **k, &b)
  protected :saved
  def method_missing(*args) = :denied
  def run = public_send(:saved, 7)
  def explicit = self.public_send(:saved, 7)
end
p Row.run
p Row.explicit
