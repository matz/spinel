# A class with its own alias_method: `alias_method m, m` with a name the run gives calls it.
class A
  def self.alias_method(a, b) = 42
  def self.keep(m) = alias_method(m, m)
end
p A.keep([:missing, :x][ARGV.size])
