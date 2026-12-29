# A constant that holds Enumerator::Lazy, beside a class Lazy of the program's.
class Lazy; end
Lz = Enumerator::Lazy
lz = [1, 2].lazy
p Lz, Lz.name, Lz == Lazy, lz.class == Lz
p Lz === lz, Lz === Lazy.new, Lazy === lz, lz.is_a?(Lz)
module W
  class Lazy; end
  Inner = Enumerator::Lazy
  z = [3].lazy
  p Inner, Inner === z, Inner === Lazy.new, Lazy === z
end
