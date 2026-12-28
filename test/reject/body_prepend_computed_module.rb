# prepend of a module the caller passes, in a class method: refused.
module M; def hi = :m; end
class K
  def self.setup(m) = prepend(m)
  def hi = :k
end
K.setup(M)
p K.new.hi
