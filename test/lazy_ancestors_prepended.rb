# A module prepended to Enumerator::Lazy, and one included in it that
# includes Enumerable, which Enumerator has already.
module M; end
module Q; include Enumerable; end
class Enumerator
  class Lazy
    include Q
    prepend M
  end
end
z = [1].lazy
p z.class.ancestors.take(6), M === z, Q === z, Enumerator === z
p Enumerator::Lazy <= Q, Enumerator <= Q
