# member? is a method of its own: a reopened include? does not answer it.
class Array
  def include?(x)
    puts "inc"
    x == 9
  end
end

class Hash
  def include?(x)
    puts "hinc"
    false
  end
end

class Range
  def include?(x)
    puts "rinc"
    x == 99
  end
end

p [1, 2].member?(9)
p [1, 2].member?(2)
p [1, 2].include?(9)
p ["a", :b].member?(:b)
p({ a: 1 }.member?(:a))
p({ a: 1 }.include?(:a))
p (1..3).member?(2)
p (1..3).member?(99)
p (1..3).include?(2)
