# A method a program adds to Enumerator or Random runs on a receiver whose
# class is known only at run time.
class Enumerator
  def nz = self.next
  def nb(a, b = 2) = [a, b, self.next]
  def str = "s#{self.next}"
  def nm = 5
end
class Random
  def dbl(x) = [x * 2, seed]
  def nm = "r"
end
class Foo
  def nm = :foo
  def nz = :z
end
x = [[1,2,3].each, Foo.new, Random.new(4), nil]
p x[0].nz
p x[0].nb(3)
p x[0].str
p x[1].nz
p x[2].dbl(5)
x.each { |v| p v.nm unless v.nil? }
begin
  x[3].nz
rescue NoMethodError => e
  puts e.message
end
begin
  x[2].nz
rescue NoMethodError => e
  puts e.message
end
p x[0].respond_to?(:nz), x[2].respond_to?(:dbl), x[0].respond_to?(:dbl)
p x[0].send(:nm), x[2].public_send(:dbl, 1)
p x[0]&.nm
