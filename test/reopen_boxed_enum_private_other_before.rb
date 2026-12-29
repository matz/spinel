# A visibility call for an unrelated method in an earlier reopening does not
# mark a later Enumerator or Random method as already defined.
def ask_size(v) = v.size

class Enumerator
  def other = 1
  private :other
end

class Random
  def other = 1
  private :other
end

class Box
  def seed = 5
end

p ask_size([[1, 2].each, 2][ARGV.size])
r = [Random.new(1), Box.new][ARGV.size]
p r.seed

class Enumerator
  def size = 99
end

class Random
  def seed = 99
end

p [1, 2].each.size
p Random.new(1).seed
