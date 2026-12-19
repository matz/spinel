# Visibility words named on a class or module from outside its body, with
# literal names: the class method, send of the private word, a class_eval
# block of words, and a builtin module's function.
module M
  def self.f = 1
  def self.g = 2
end
M.private_class_method :f
p((M.f rescue :private))
p M.g
p M.respond_to?(:f)

class K
  def g = 2
  def h = 3
  def self.cf = 4
  def self.cg = 5
end
K.send(:private, :g)
p((K.new.g rescue :private))
p K.new.h
p K.private_method_defined?(:g)
K.__send__(:protected, "h")
p((K.new.h rescue :protected))
p K.protected_method_defined?(:h)
K.class_eval { private_class_method :cf }
p((K.cf rescue :private))
K.module_eval do
  private_class_method :cg
  public_class_method :cf
end
p K.cf
p((K.cg rescue :private))

Math.private_class_method :cbrt
begin
  Math.cbrt(8)
rescue NoMethodError => e
  puts e.message
end
p Math.sqrt(4)
p Math.respond_to?(:cbrt)
p Math.respond_to?(:cbrt, true)
