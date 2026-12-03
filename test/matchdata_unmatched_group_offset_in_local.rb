# MatchData#begin / #end / #bytebegin / #byteend answer nil for a group
# that took no part in the match, also when the answer is stored in a
# local or handed to a method.
md = /a( b)? (c)/.match("a c")
p md.end(1)
x = md.end(1)
p x
y = md.begin(1)
p y
z = md.bytebegin(1)
p z
e = md.byteend(1)
p e

def show(v) = p(v)
show(md.end(1))
show(md.begin(2))

w = md.begin(2)
p w
p w + 1

def twice(v) = v.nil? ? :none : v * 2
p twice(md.begin(2)), twice(md.begin(1))
p [md.begin(1), md.end(2)]

n = /(?<x>q)?(?<y>r)/.match("r")
s = n.begin(:x)
t = n.end("y")
p s, t

(0..2).each do |i|
  b = md.begin(i)
  p [i, b, b.nil?]
end
