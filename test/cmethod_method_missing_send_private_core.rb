# send and __send__ reach a private method, so a private Kernel method they
# name on a class or module stays Kernel's, whether or not the class has a
# method_missing of its own; public_send, like a plain call, finds it missing
# and reaches the hook.
class K
  def self.method_missing(n, *a) = [:mm, n, a]
  def self.respond_to_missing?(n, p = false) = true
end
module M
  def self.method_missing(n, *a) = [:mod, n, a]
  def self.respond_to_missing?(n, p = false) = true
end
class Plain; end
p K.send(:format, "%d", 2)
p K.__send__(:format, "%d", 3)
p K.public_send(:format, "%d", 4)
p K.format("%d", 5)
p M.send(:format, "%x", 255)
p M.public_send(:format, "%d", 6)
p Plain.send(:format, "%05.1f", 2.5)
Plain.__send__(:puts, "out")
