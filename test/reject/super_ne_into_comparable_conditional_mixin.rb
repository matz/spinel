# spinel: reject-unsupported: K.!=: a `super` into the `!=` the program gives Comparable is not supported
# Nor one whose include may not run: it did here (CRuby prints :hit).
module M0
  def !=(o) = :hit
end
module M1
  include M0 if ARGV.empty?
end
module Comparable
  include M1
end
class K < String
  def !=(o) = super
end
p(K.new("a") != "a")
