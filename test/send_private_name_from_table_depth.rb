# A container first reached down a long chain of reads, where the depth of
# the search ends, is searched again when a shorter path reaches it.
class Hd
  def on_a = :a
  def on_b = :b
  def on_c = :c
end
o = Hd.new
s = ARGV.size.zero? ? "b" : "a"
k = [[[[:"on_#{s}"]]]]
h = k[0]
g = h[0]
a3 = g[0]
a2 = a3[0]
a1 = a2[0]
if ARGV.size > 5
  z = a1[0]
else
  z = g[0]
end
p o.send(z[0])
