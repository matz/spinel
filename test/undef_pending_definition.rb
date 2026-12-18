# The load walk does not install definitions made by a method body
# until later. Both methods exist when the undef actually runs.
class Pending
  def self.method_added(name); end
  def self.make
    def a = 1
  end
  make
  def b = 2
  undef a, b
end
p Pending.method_defined?(:a), Pending.method_defined?(:b)
