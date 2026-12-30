# spinel: reject-unsupported: K.!=: a `super` into the `!=` the program gives Enumerable is not supported
# The same through Array's Enumerable, and an alias a module mixed into that
# one makes (CRuby prints :hit).
module M
  def differs(o) = :hit
  alias != differs
end
module Enumerable
  if ARGV.empty?
    include M
  end
end
class K < Array
  def !=(o) = super
end
p(K.new([1]) != [1])
