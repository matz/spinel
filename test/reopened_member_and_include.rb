class Array
  def member?(x)
    puts "mine"
    x == 9
  end
  def include?(x)
    puts "inc"
    x == 9
  end
end
class Hash
  def member?(k)
    puts "hmine"
    k == :zz
  end
  def include?(k)
    puts "hinc"
    k == :yy
  end
end
p [1, 2].member?(9)
p [1, 2].include?(9)
p({ a: 1 }.member?(:zz))
p({ a: 1 }.include?(:yy))
