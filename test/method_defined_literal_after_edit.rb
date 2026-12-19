class K
  def f = 1
  def g = 2
  def self.hide(n) = private(n)
  def self.publish(n) = public(n)
end
n = :f
K.hide(n)
K.hide(:g)
class K
  protected :f
end
p K.protected_method_defined?(n, false)
p K.private_method_defined?(:g, false)
class K
  public "f", :g
end
p K.public_method_defined?(n, false)
p K.public_method_defined?(:g, false)
K.publish(n)
class K
  private :f
end
p K.private_method_defined?(n, false)
K.publish(n)
p K.public_method_defined?(n, false)

# The first name takes effect even though the next one is undefined.
class K
  def self.drop(n) = undef_method(n)
end
K.hide(:f)
K.drop(:g)
begin
  class K
    public :f, :g
  end
rescue NameError => e
  p e.name
end
p K.public_method_defined?(n, false)
