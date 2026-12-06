# A reopened member? or include? calls super: CRuby's is Enumerable's,
# which searches the elements each gives. For an Array that is what the
# builtin's own answers; for a Hash the elements are its pairs, not its
# keys; a Range's are the values it steps through.
class Array
  def member?(x)
    puts "mine"
    super
  end

  def include?(x)
    puts "inc"
    super(x) || x == 9
  end
end

class Hash
  def member?(x)
    puts "hmine"
    super(x)
  end

  def include?(x)
    puts "hinc"
    super
  end
end

class Range
  def member?(x)
    puts "rmine"
    super
  end

  def include?(x)
    puts "rinc"
    super
  end
end

p [1, 2].member?(9)
p [1, 2].member?(2)
p [1, 2].include?(9)
p %w[a b].member?("a")
p ["a", :b, 1.5].include?(:b)
h = { a: 1, "b" => 2 }
p h.member?(:a)
p h.member?([:a, 1])
p h.include?(["b", 2])
p h.include?("b")
p h.key?(:a)
p({}.member?(1))
p (1..3).member?(2)
p (1..3).include?(7)
p (1..3).member?(1.5)
x = [[1, 2], "s"][ARGV.size]
p x.member?(2)
p x.include?(3)

def chk(v, x) = v.member?(x)
p chk([1], 1)
p chk({ 1 => 2 }, [1, 2])
p chk(1..2, 2)
