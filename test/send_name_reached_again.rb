# A list of names from outside the program, reached first through a chain of variables too long to follow to its end
# and then directly: the second way is followed all the same.
class App
  def start = puts("started")
end
x = ARGV
h = x
g = h
f = g
e = f
d = e
c = d
b = c
a = b
a = x
App.new.send(a[0])
