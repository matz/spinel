class Range
  def each
    yield 1
    puts "again"
    yield 2
  end
end
class Seed
  def +(x)
    p x
    self
  end
end
def total(seed)
  p (1..3).sum(seed) { |x| x }.class
end
total(0)
total(0.5)
total(Seed.new)
