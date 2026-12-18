class Pair
  def initialize = @n = 0
  def self.===(x)
    puts :qual
    x.is_a?(Pair)
  end
  def deconstruct
    @n += 1
    puts :decon
    [@n, "x"]
  end
end
[Pair.new, 0].each do |v|
  case v
  in Pair[2, _] | Pair[1, _] then puts :second
  else puts :miss
  end
end
[Pair.new, 0].each do |v|
  case v
  in Pair[2, _] then puts :first
  in Pair[1, y] then p y
  else puts :miss
  end
end
