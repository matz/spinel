# Executable class and module bodies before Enumerator or Random reopenings
# run the builtin method.
def ask_size(v) = v.size

class BeforeClass
  p ask_size([[1, 2].each, 2][ARGV.size])
  x = [Random.new(1), Object.new][ARGV.size]
  p x.seed
end

module BeforeMod
  p ask_size([[1, 2, 3].each, 2][ARGV.size])
  x = [Random.new(2), Object.new][ARGV.size]
  p x.seed
end

class Enumerator
  def size = 99
end

class Random
  def seed = 99
end

p [1, 2].each.size
p Random.new(1).seed
