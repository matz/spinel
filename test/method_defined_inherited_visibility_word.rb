class Parent
  def f = 1
  def g = 2
  def h = 3
end
class Child < Parent
  def self.change
    protected :f
    public :g
    private :h
    public :h
  end
end

p Child.method_defined?(:f, false)
p Child.public_method_defined?(:f)
Child.change
p Child.method_defined?(:f, false)
p Child.protected_method_defined?(:f, false)
p Child.public_method_defined?(:f)
p Child.public_method_defined?(:g, false)
p Child.public_method_defined?(:h, false)
p Parent.public_method_defined?(:f, false)

class Other < Parent
  def self.change
    protected :f
  end
end
class Leaf < Other
end

Other.change unless ARGV.empty?
Leaf.change
p Other.protected_method_defined?(:f, false)

class Custom < Parent
  def self.protected(*args) = :noop
  def self.change
    protected :f
  end
end
Custom.change
p Custom.protected_method_defined?(:f, false)
