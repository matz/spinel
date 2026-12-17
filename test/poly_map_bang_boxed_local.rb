# `w = x.map! { }` on a value that may be an Array or another class, with w a
# local that holds a box: the value is the Array itself.
x = ARGV.size > 99 ? 3 : [1, 2]
w = x.map! { |e| e } if x.is_a?(Array)
p w
p w.equal?(x)
def cv(v) = (w = v.map! { |e| e * 2 } if v.is_a?(Array); w)
p cv([1, 2]), cv(3)
def cw(v)
  if v.is_a?(Array)
    w = v.map! { |e| e.to_s }
    w
  else
    v
  end
end
a = [1, 2]
p cw(a), a, cw(4)
y = [[3, 4], 5][ARGV.size]
z = y.map! { |e| e + 1 }
z = nil if ARGV.size > 99
p z, y
