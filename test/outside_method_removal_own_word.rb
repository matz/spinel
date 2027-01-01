# A class with an undef_method of its own keeps the call.
class K
  def s = 1
  def self.undef_method(n) = puts("own #{n}")
end
K.undef_method :s
p K.new.s
x = 3
K.class_eval do
  puts x
  remove_method :s
end
p((K.new.s rescue $!.class))
