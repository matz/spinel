# A visibility word a method's body runs changes the names ahead of one the
# class has no method of, then raises NameError for that one; the names
# past it stay as they were.
class A
  def a = 1
  def b = 2
  def c = 3
  def d = 4
  def self.setup
    private :a, :nope, :b
  end
  def self.setup2
    protected :c, "nope2"
  end
  def self.setup3
    private :nope3, :d
  end
  def self.never
    private :d, :nope4
  end
end

p A.private_method_defined?(:a)
begin
  A.setup
rescue NameError => e
  p e.message
end
p A.private_method_defined?(:a)
p A.public_method_defined?(:b)
begin
  A.setup2
rescue NameError => e
  p e.message
end
p A.protected_method_defined?(:c)
begin
  A.setup3
rescue NameError => e
  p e.message
end
p A.public_method_defined?(:d)
begin
  A.new.a
rescue NoMethodError => e
  p e.message
end
p A.new.b

# in a class_eval block in a method's body
class B
  def x = 1
  def y = 2
end
def setup_b
  B.class_eval do
    private :x, :missing, :y
  end
end
p B.private_method_defined?(:x)
begin
  setup_b
rescue NameError => e
  p e.message
end
p B.private_method_defined?(:x)
p B.public_method_defined?(:y)

# a run the caller decides
class C
  def z = 1
  def self.go = private(:z, :gone)
end
begin
  C.go if ARGV.empty?
rescue NameError => e
  p e.message
end
p C.private_method_defined?(:z)
