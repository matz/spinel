def put_key(k:) = (k[k.size + 2] = 9)
def by_keyword(z)
  a = [3, 1, 2, 2]
  put_key(k: a) if z
  i = 0
  while i < a.size
    v = a[i]
    p v
    i += 1
  end
end

by_keyword(nil)
by_keyword(1)

def key(k:) = k
def float_by_keyword(z)
  a = [3.5, 1.5, 2.5, 2.5]
  c = key(k: a)
  c[c.size + 2] = 9.5 if z
  i = 0
  while i < a.size
    v = a[i]
    p v
    i += 1
  end
end

float_by_keyword(nil)
float_by_keyword(1)

def read_array(items:)
  i = 0
  while i < items.size
    v = items[i]
    p v
    i += 1
  end
end

a = [1, 2]
a[4] = 5
read_array(items: a)

# a write past the end by a literal index, and one through a boxed keyword
def past(items:) = items[4] = 7
b = [1, 2]
past(items: b)
p b.map { |x| x.nil? }
class Row
  def initialize(n, items:, **o) = items[4] = n
end
c = [1.5]
Row.new(2.5, items: c, z: 1)
c.each { |x| p x }
def any(items:) = items[3] = 7
d = [1, 2]
any(items: d)
any(items: { 1 => 2 })
p d.map { |x| x.nil? }
