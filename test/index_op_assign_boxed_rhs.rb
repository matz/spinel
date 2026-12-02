# An op-assign into an Integer or Float Array whose value is boxed
# (`r[0] -= h[:b]` with a Rational in the hash) stores the Rational, Float
# or Complex the operation answers, and so does a plain store of a value
# read out of an Integer table (`a[1][1] = a[0][1] * q`): the array widens
# to hold it instead of truncating it or refusing the store.
h = {a: 1, b: Rational(1, 2), c: 2.5, d: Complex(1, 2)}

r = [1, 2]
r[0] -= h[:b]
p r

f = [1, 2]
f[1] -= h[:c]
p f

x = [1, 2]
x[0] *= h[:d]
p x

fl = [1.0, 2.0]
fl[1] *= h[:d]
p fl

n = [1, 2, 3]
n[2] += h[:a]
p n

class Acc
  def initialize; @r = [1, 2]; end
  def take(h); @r[0] -= h[:b]; @r; end
end
p Acc.new.take(h)

def add_into(arr, h)
  arr[1] += h[:b]
  arr
end
y = [5, 6]
add_into(y, h)
p y

q = Rational(1, 3)
a = [[1, 2], [3, 4]]
a[1][1] = a[0][1] * q
p a

b = [[1, 2], [3, 4]]
b[1][0] = b[0][1] * 1.5
p b

c = [[1, 2], [3, 4]]
c[0][0] = Complex(1, 1) * c[1][0]
p c

i = [[1, 2], [3, 4]]
i[1][1] = i[0][1] * 3
p i
