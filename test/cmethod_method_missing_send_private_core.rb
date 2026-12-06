# public_send, like a plain call, finds a private Kernel method missing on a
# class with its own method_missing and reaches the hook.
class K
  def self.method_missing(n, *a) = [:mm, n, a]
  def self.respond_to_missing?(n, p = false) = true
end
p K.public_send(:format, "%d", 4)
p K.format("%d", 5)
