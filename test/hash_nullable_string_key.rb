# A String key that can be the nil a caller passes or a branch leaves is
# stored as nil, not refused: a String-keyed Hash has no nil key, so the
# Hash the key goes into is boxed.

def pair(a, r) = { a => r }
p pair(nil, 1)
p pair("k", 2)

def with_more(a) = { a => 1, "z" => 2 }
p with_more(nil)
p with_more("k").key?("k")

def set(a, r)
  x = {}
  x[a] = r
  x
end
p set(nil, 3)
p set("k", 4)

def put(a, r)
  x = {}
  x.store(a, r)
  x
end
p put(nil, 5)
p put("k", 6)

k = ARGV.empty? ? nil : "a"
p({ k => 7 })
y = {}
y[k] = 8
p y
p y.key?(nil)

def kept(k)
  return {} unless k
  { k => 9 }
end
p kept(nil)
p kept("s")
