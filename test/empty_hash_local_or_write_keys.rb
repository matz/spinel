# An empty-hash local whose key stores happen after it escapes through
# `||= yield`, a container store, or a block tail uses PolyPolyHash.

STORAGE = {}

def fetch(key)
  STORAGE[key] ||= yield
end

caches = fetch(:caches) do
  c = {}
  c
end
caches[String] = 1
p caches

# second call reads the stored hash back
fetch(:other) do
  c = {}
  c
end
other = fetch(:other) { raise "unused" }
other[Integer] = 2
p other

# direct ||= without yield
DIRECT = {}
d = (DIRECT[:a] ||= (x = {}; x))
d[String] = 3
p d

# ivar-backed ||= yield
class Store
  def initialize
    @slots = {}
  end

  def fetch(key)
    @slots[key] ||= yield
  end
end

s = Store.new
iv = s.fetch(:k) do
  h = {}
  h
end
iv[String] = 4
p iv

# plain store and read back through a constant
PLAIN = {}
pl = {}
PLAIN[:k] = pl
got = PLAIN[:k]
got[String] = 5
p got

# block-local empty hash from Hash#fetch and next in map
df = {}.fetch(:x) do
  h = {}
  h
end
df[:z] = 6
p df

rows = [1, 2].map do |n|
  if n > 1
    a = {}
    next a
  end
  b = {}
  b
end
rows[0][:a] = 7
rows[1][String] = 8
p rows
