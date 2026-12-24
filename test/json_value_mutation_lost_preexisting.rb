h = {"x" => String.new("v")}
x = h["x"]
x << "!"
p h
a = "a,b".split(",")
h2 = {"k" => a[0]}
y = h2["k"]
y << "?"
p h2, a
require "json"
s = JSON.parse('{"x":"v"}')
s["x"] << "!"
p s
z = s["x"]
z << "!"
p s
