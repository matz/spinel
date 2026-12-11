# A class method is there before a later def whose visibility a word changes, at any
# count the def takes: respond_to?, singleton_methods and defined? read the name's
# presence, on a builtin's class side and on a program module's alike.

module M; def self.s = 0; end

def a = [Math.respond_to?(:cbrt), Math.singleton_methods.include?(:cbrt), defined?(Math.cbrt)]
def b = [Math.respond_to?(:log2), Math.singleton_methods.include?(:log2)]
def m = [M.respond_to?(:s), M.singleton_methods.include?(:s), M.respond_to?(:s, true)]

p a
p b
p m
def Math.cbrt(*) = 1
if false
  Math.private_class_method :cbrt
end
class << Math
  def log2(x = 1) = 1
  private :log2
end
class << M
  def s(x = 1) = 1
  private :s
end
p a
p b
p m
