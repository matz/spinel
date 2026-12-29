# The ancestors of Enumerator::Lazy where the program opens it, and
# Enumerator, to include modules, one of them under a condition.
module M; end
module Q; include Enumerable; end
module Marker; end
module Never; end
class Enumerator
  include M
end
z = [1].lazy
p z.class.ancestors.take(4)
class Enumerator::Lazy
  include M
  include Q
  include Marker if ARGV.empty?
  include Never unless ARGV.empty?
end
p Enumerator::Lazy.superclass, Enumerator::Lazy.ancestors.take(6)
p z.class.ancestors.count(M), z.class.ancestors.count(Enumerable)
p M === z, Q === z, Marker === z, Never === z, Enumerator === z
p Enumerator.ancestors.take(3), [1].each.is_a?(Q)
