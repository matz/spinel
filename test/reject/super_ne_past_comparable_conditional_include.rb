# spinel: reject-unsupported: K.!=: a `super` into the `!=` the program gives M is not supported
# A class that includes Comparable itself gets no copy of what Comparable
# includes under a condition: it did run here (CRuby prints :hit).
module M
  def !=(o) = :hit
end
module Comparable
  include M if ARGV.empty?
end
class K
  include Comparable
  def <=>(o) = 0
  def !=(o) = super
end
p(K.new != 1)
