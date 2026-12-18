class Op
  def initialize(a)
    @a = a
  end
  def to_str
    puts "convert"
    @a << 3
    "+"
  end
end
def seed
  puts "seed"
  10
end
a = [1,2]
p a.reduce(seed, Op.new(a))
p a
b = [1,2]
p b.reduce(Op.new(b))
p b
