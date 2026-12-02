# `self.class.send(:new, ..)` bypasses a private_class_method :new, also when
# the receiver's class has subclasses (the bundled matrix gem's new_matrix)
class K
  def initialize(a) = @a = a
  private_class_method :new
  def self.make(a) = new(a)
  def dbl = self.class.send(:new, @a * 2)
  def a = @a
end
class Sub < K; end
p K.make(2).dbl.a
p Sub.make(3).dbl.class
p Sub.make(3).dbl.a
begin
  K.new(1)
rescue NoMethodError => e
  puts e.message
end
begin
  K.public_send(:new, 1)
rescue NoMethodError => e
  puts e.message
end
