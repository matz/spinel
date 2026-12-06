# send and __send__ reach a private method, so a private Kernel method they
# name on a class with its own method_missing is Kernel's, not the hook's
# (CRuby prints "2" and "3"); calling Kernel's method on a class that way is
# not supported, so the program is refused rather than sent to the hook.
class K
  def self.method_missing(n, *a) = [:mm, n, a]
  def self.respond_to_missing?(n, p = false) = true
end
p K.send(:format, "%d", 2)
p K.__send__(:format, "%d", 3)
