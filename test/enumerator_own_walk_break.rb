# A zip, inject or sum the program gives Enumerator, called with a block that breaks.
class Enumerator
  def zip(a, b = nil)
    yield a.size * 10 + (b ? b.size : 0)
  end
  def inject(a)
    yield a + 100
  end
  def sum(a = 0)
    yield a + 200
  end
end
p [1].each.zip([1, 2], [3]) { |n| break n }
p [1].each.zip([2]) { |n| break n }
p [1, 2].each.inject(5) { |n| break n }
p [1, 2].each.sum(5) { |n| break n }
p [1, 2].each.sum { |n| break n }
p [1, 2].zip([3, 4], [5, 6]) { |row| break row }
p [1, 2].inject(5) { |a, b| break [a, b] }
