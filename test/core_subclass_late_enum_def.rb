# A class over Array, Hash or String that defines one of the builtin's
# methods after a call of it: the earlier call runs the builtin's own, with
# or without a block, and a later one the class's.
class ACycle < Array; end
a = ACycle.new([3, 1])
r = a.cycle(2) { |x| p x }
p r
class ACycle
  def cycle(n = nil, &b) = :mine
end
p a.cycle(2) { |x| p x }

class ADetect < Array; end
a = ADetect.new([3, 1, 2])
p a.detect { |x| x < 3 }
class ADetect
  def detect(&b) = :mine
end
p a.detect { |x| x < 3 }

class AFindAll < Array; end
a = AFindAll.new([3, 1, 2])
p a.find_all { |x| x < 3 }
class AFindAll
  def find_all(&b) = :mine
end
p a.find_all { |x| x < 3 }
p a.find_all

class ASelect < Array; end
a = ASelect.new([3, 1, 2])
p a.select { |x| x < 3 }
class ASelect
  def select(&b) = :mine
end
p a.select { |x| x < 3 }

class AMinmaxBy < Array; end
a = AMinmaxBy.new([3, 1, 2])
p a.minmax_by { |x| -x }
class AMinmaxBy
  def minmax_by(&b) = :mine
end
p a.minmax_by { |x| -x }

# (the copy of min_by calls helpers of its own)
class AMinBy < Array; end
a = AMinBy.new([3, 1, 2])
p a.min_by(2) { |x| x }
class AMinBy
  def min_by(n = nil, &b) = :mine
end
p a.min_by(2) { |x| x }

class AChunkWhile < Array; end
a = AChunkWhile.new([1, 2, 4, 5])
p a.chunk_while { |x, y| y == x + 1 }.then { |v| v.is_a?(Symbol) ? v : v.to_a }
class AChunkWhile
  def chunk_while(&b) = :mine
end
p a.chunk_while { |x, y| y == x + 1 }.then { |v| v.is_a?(Symbol) ? v : v.to_a }

class ASliceWhen < Array; end
a = ASliceWhen.new([1, 2, 4, 5])
p a.slice_when { |x, y| y != x + 1 }.then { |v| v.is_a?(Symbol) ? v : v.to_a }
class ASliceWhen
  def slice_when(&b) = :mine
end
p a.slice_when { |x, y| y != x + 1 }.then { |v| v.is_a?(Symbol) ? v : v.to_a }

class AChunk < Array; end
a = AChunk.new([1, 3, 2])
p a.chunk { |x| x.odd? }.then { |v| v.is_a?(Symbol) ? v : v.to_a }
class AChunk
  def chunk(&b) = :mine
end
p a.chunk { |x| x.odd? }.then { |v| v.is_a?(Symbol) ? v : v.to_a }

class HCycle < Hash; end
h = HCycle.new
h[:a] = 1
h[:b] = 2
p h.cycle(1) { |x| p x }
class HCycle
  def cycle(n = nil, &b) = :mine
end
p h.cycle(1) { |x| p x }

class HDetect < Hash; end
h = HDetect.new
h[:a] = 1
h[:b] = 2
p h.detect { |k, v| v > 1 }
class HDetect
  def detect(&b) = :mine
end
p h.detect { |k, v| v > 1 }

class HFindAll < Hash; end
h = HFindAll.new
h[:a] = 1
h[:b] = 2
p h.find_all { |k, v| v > 1 }
class HFindAll
  def find_all(&b) = :mine
end
p h.find_all { |k, v| v > 1 }

class HToH < Hash; end
h = HToH.new
h[:a] = 1
p h.to_h { |k, v| [v, k] }
class HToH
  def to_h(&b) = :mine
end
p h.to_h { |k, v| [v, k] }

class HMinmaxBy < Hash; end
h = HMinmaxBy.new
h[:a] = 1
h[:b] = 2
p h.minmax_by { |k, v| -v }
class HMinmaxBy
  def minmax_by(&b) = :mine
end
p h.minmax_by { |k, v| -v }

class SEachLine < String; end
s = SEachLine.new("a\nb")
s.each_line { |l| p l }
class SEachLine
  def each_line(&b) = :mine
end
p s.each_line { |l| p l }
