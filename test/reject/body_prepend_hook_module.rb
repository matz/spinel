# The same for prepend and a prepended hook, on a class with a subclass.
module M
  def self.prepended(base) = puts("prepended to #{base}")
end
class K
  def self.setup = prepend(M)
end
class L < K; end
K.setup
