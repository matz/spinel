# A builtin class method stays present before a later def whose visibility a
# word changes, where the program also lists the singleton methods of a
# value of more than one type.
p [Math.respond_to?(:cbrt), [Math, 1][0].singleton_methods.include?(:cbrt), defined?(Math.cbrt)]
def Math.cbrt(*) = 1
if false
  Math.private_class_method :cbrt
end
p [Math, 1][0].singleton_methods.include?(:cbrt)
p [Math, 1][0].respond_to?(:cbrt), Math.respond_to?(:cbrt)
class << Math
  def log2(x = 1) = 1
  private :log2
end
p Math.respond_to?(:log2), Math.singleton_methods.include?(:log2), [Math, 1][0].singleton_methods.include?(:log2)
