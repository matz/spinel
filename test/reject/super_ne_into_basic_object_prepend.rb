# spinel: reject-unsupported: K.!=: a `super` into the `!=` the program gives BasicObject is not supported
# So does one prepended to BasicObject itself (CRuby prints :hit).
module M
  def !=(o) = :hit
end
class BasicObject
  prepend ::M if ::ARGV.empty?
end
class K < Array
  def !=(o) = super
end
p(K.new([1]) != [1])
