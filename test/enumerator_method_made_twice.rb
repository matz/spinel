# A reopened Enumerator whose method is defined twice keeps the methods the
# program gives it, on a boxed value too, where a method of the program's calls
# that name.
class Enumerator
  def size = 99
  def to_s = "my to_s"
  def zz = :zz
end
def show(x)
  p x.to_s
  p((x.zz rescue 0))
  p x.respond_to?(:zz)
end
def count(x) = x.size
p count([[1, 2], "abc"][ARGV.size])
[1.step(10, 3), [1, 2].each, 2].each do |x|
  next if x == 2
  p count(x)
  show(x)
end
class Enumerator
  def size = 7
end
[1.step(10, 3), [1, 2].each, 2].each do |x|
  next if x == 2
  p count(x)
  show(x)
end
