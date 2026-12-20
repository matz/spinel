class Range
  def each
    p yield(2)
    p yield(4)
  end
end

class Seed
  def +(value)
    p value
    self
  end
end

p (1..3).sum(Seed.new) { |x| x * 2 }.class
p (1..3).sum(5) { |x| x * 2 }
p (1..3).sum { |x| x * 2 }
