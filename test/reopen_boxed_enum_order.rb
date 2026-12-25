# A boxed Enumerator or Random asked before the reopening that adds the
# method keeps the builtin's.
def t(x) = p(x.size)
def u(x) = p((x.nz rescue :no))
def r(x) = p((x.seed2 rescue :no))
x = [[1, 2].each, 2][ARGV.size]
g = [Random.new(1), 2][ARGV.size]
t(x)
u(x)
r(g)
class Enumerator
  def size = 99
  def nz = :nz
end
class Random
  def seed2 = :s
end
