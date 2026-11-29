# A public_send on self in a top-level def, of a name a class of the program
# also defines: an instance of that class runs its own method, any other
# self (main, a String, an Integer) the public top-level def, with its
# arguments, its block, and a block's break
public def pm(a = 1, k: 2) = [:pm, self.class, a, k]
public def py(a = 0) = [:py, self.class, a, yield(a + 1)]
def ps1 = public_send(:pm)
def ps2 = self.public_send(:pm, 5, k: 6)
def ps3 = "#{public_send(:pm, 7)} #{self.public_send(:pm, 8)}"
def py1 = self.public_send(:py) { |v| v * 10 }
def py2 = [1, 2].map { |x| public_send(:py, x) { |v| v + 100 } }
def py3 = public_send(:py) { break :broke }
def pk(&k) = public_send(:py, 3, &k)
class R
  def pm(a = 0, k: 0) = [:r_pm, a, k]
  def py(a = 0) = [:r_py, a]
end
[self, R.new, "s", 4].each do |r|
  p r.send(:ps1), r.send(:ps2), r.send(:ps3)
  p r.send(:py1), r.send(:py2), r.send(:py3), r.send(:pk) { |v| -v }
end
p ps1, py3, [ps1, "z".send(:ps2)].size
