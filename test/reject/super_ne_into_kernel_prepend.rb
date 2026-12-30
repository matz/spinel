# spinel: reject-unsupported: K.!=: a `super` into the `!=` the program gives Kernel is not supported
# A module prepended to Kernel stands ahead of BasicObject for every class,
# one with no builtin superclass too (CRuby prints :hit).
module M
  def !=(o) = :hit
end
module Kernel
  prepend M if ARGV.empty?
end
class K
  def !=(o) = super
end
p(K.new != 1)
