# A store past the end of an Integer or Float Array made through another
# name of it (a local, a parameter, an object's reader) leaves nil in the
# gap, which a read and an iteration through the first name see.
class Box
  def initialize(v) = @v = v
  def v = @v
end
b = [1.5]
Box.new(b).v[2] = 2.5
p b
b.zip(b) { |x, y| p [x, y] }
bf = [1.5]
cf = bf
cf[2] = 2.5
bf.zip(bf) { |x, y| p [x, y] }
bf.each { |x| p x }
p bf.map { |x| x }
def st_f(a) = a[2] = 2.5
df = [1.5]
st_f(df)
df.each { |x| p x }
df.zip(df) { |x, y| p [x, y] }
b = [1]
c = b
c[2] = 2
b.zip(b) { |x, y| p [x, y] }
b.each { |x| p x }
p b.map { |x| x }
def st_i(a) = a[2] = 2
d = [1]
st_i(d)
d.each { |x| p x }
d.zip(d) { |x, y| p [x, y] }
