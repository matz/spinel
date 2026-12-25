class Box
  def at(*a) = "box"
end
arr = [+"a", +"b"]
o = [Box.new, arr][1]
x = o.at(0); x << "!"
p arr
y = arr.at(1); y << "?"
p arr
