# A class method includes the module its caller passes. The run picks the
# module, so the class table cannot hold the mixin: refused, where the call
# used to be skipped and `hi` raised NameError.
module M; def hi = :hi; end
class K
  def self.setup(m) = include(m)
  def run = hi
end
K.setup(M)
p K.new.run
