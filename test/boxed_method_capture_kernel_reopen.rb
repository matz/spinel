# Kernel's instance method is bound to the receiver in the box. A nearer
# class method wins, even when the inherited method is private.
module Kernel
  def kernel_mark(x) = [self, x]
  private def hidden_mark = self
end
class Marked
  def self.hidden_mark = :own
end
class Plain; end

[Marked, Plain, String, 42].each do |v|
  m = v.method('kernel_mark')
  p m.name, m.call(1), v.public_method(:kernel_mark).call(2)
  p v.method(:hidden_mark).call
  begin
    p v.public_method(:hidden_mark).name
  rescue NameError => e
    p e.message
  end
end
