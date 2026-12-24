s = "ab"
a = [s]
t = +a[0]
t << "c"
p s, a
u = +"lit"
u << "x"
p u
f = "frozen".freeze
g = +f
g << "!"
p f, g
class MyS < String; end
m = MyS.new("q")
p((+m).class)
