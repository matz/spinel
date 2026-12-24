class Stamp < Time
  def to_s = "STAMP"
end
def show(x) = puts(x)
a = Stamp.at(0).utc
show(a)
b = [Stamp.at(0).utc, 1].first
puts b
x = true ? a : 5
puts x
puts(a.getlocal("+00:00"))
puts a.dup
puts a + 0
