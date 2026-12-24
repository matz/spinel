class Box
  def at(*a) = "box"
  def take(*a) = ["box"]
  def min(*a) = "box"
end
def args(*a) = ARGV.size > 5 ? [] : a
arr = [+"a", +"b"]
o = [Box.new, arr][1]
x = o.at(*args(0)); x << "!"
p arr
y = o.take(*args(1)); y[0] << "?"
p arr
z = o.min(*args); z << "#"
p arr
