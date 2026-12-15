# Nested typed Hashes extracted via delete, fetch, Array pop/shift/delete_at,
# or container iterators widen when keys of another kind are stored into them.

def stringify!(o)
  case o
  when Hash
    o.keys.each { |k| o[k.to_s] = stringify!(o.delete(k)) }
  when Array
    o.map! { |e| stringify!(e) }
  end
  o
end

def symbolize!(o)
  if o.is_a?(Hash)
    o.keys.each { |k| o[k.to_sym] = symbolize!(o.delete(k)) }
  end
  o
end

def stringify_fetch!(o)
  if o.is_a?(Hash)
    o.keys.each do |k|
      v = o.fetch(k)
      o.delete(k)
      o[k.to_s] = stringify_fetch!(v)
    end
  end
  o
end

def stringify_fetch_default!(src, key)
  v = src.fetch(key, { d: 2 })
  v["x"] = 9 if v.is_a?(Hash)
  v
end

def stringify_fetch_default_rec!(o)
  if o.is_a?(Hash)
    o.keys.each { |k| o[k.to_s] = stringify_fetch_default_rec!(o.fetch(k, { d: 2 })) }
  end
  o
end

def stringify_values!(o)
  if o.is_a?(Hash)
    o.values.each { |v| stringify_values!(v) }
    o.keys.each { |k| o[k.to_s] = o.delete(k) }
  end
  o
end

def stringify_each_value!(o)
  if o.is_a?(Hash)
    o.each_value { |v| stringify_each_value!(v) }
    o.keys.each { |k| o[k.to_s] = o.delete(k) }
  end
  o
end

def stringify_each_pair!(o)
  if o.is_a?(Hash)
    o.each { |_, v| stringify_each_pair!(v) }
    o.keys.each { |k| o[k.to_s] = o.delete(k) }
  end
  o
end

def tag_hash!(o)
  o["tag"] = 1 if o.is_a?(Hash)
  o
end

class Hash
  def deep_stringify_keys!
    keys.each do |k|
      v = delete(k)
      self[k.to_s] = v.is_a?(Hash) ? v.deep_stringify_keys! : v
    end
    self
  end
end

# 2-level and 3-level nested Hash delete + key rewrite
h1 = { "a" => { b: 1 } }
stringify!(h1)
p h1

h2 = { "a" => { b: { c: 1 } } }
stringify!(h2)
p h2

h3 = { a: { "b" => { "c" => "d" } } }
symbolize!(h3)
p h3

# Nested Hash inside Array inside Hash (3 levels mixed)
h4 = { "a" => [{ b: { c: 1 } }] }
stringify!(h4)
p h4

a1 = [{ a: 1 }, { b: { c: 2 } }]
stringify!(a1)
p a1

# fetch and fetch with default
h5 = { "a" => { b: 1 } }
stringify_fetch!(h5)
p h5

h5r = { "a" => { b: 1 } }
stringify_fetch_default_rec!(h5r)
p h5r

p stringify_fetch_default!({ "a" => { b: 1 } }, "a")
p stringify_fetch_default!({ "a" => { b: 1 } }, "missing")

# Nested hash held in a local variable
inner_loc = { b: 1 }
h_loc = { "a" => inner_loc }
stringify!(h_loc)
p h_loc

# values.each, each_value, each pair
h6 = { "a" => { b: 1 } }
stringify_values!(h6)
p h6

h7 = { "a" => { b: 1 } }
stringify_each_value!(h7)
p h7

h8 = { "a" => { b: 1 } }
stringify_each_pair!(h8)
p h8

# Direct local delete
hd = { "a" => { b: 1 } }
xd = hd.delete("a")
xd["c"] = 2
p xd

# Array element extraction methods
ap1 = ["s", { b: 1 }]
p tag_hash!(ap1.pop)

ap2 = [{ b: 1 }, "s"]
p tag_hash!(ap2.shift)

ap3 = [{ b: 1 }, "s"]
p tag_hash!(ap3.delete_at(0))

ap4 = [{ b: 1 }, "s"]
p tag_hash!(ap4.first)

ap5 = [{ b: 1 }, "s"]
p tag_hash!(ap5.delete(ap5[0]))

# Direct block-parameter stores
ab = [{ b: 1 }, "s"]
ab.each { |x| x["c"] = 2 if x.is_a?(Hash) }
p ab

hb = { "a" => { b: 1 } }
hb.each_value { |v| v["c"] = 2 if v.is_a?(Hash) }
p hb

# Reopened Hash#deep_stringify_keys! (2 and 3 levels)
hr1 = { "a" => { b: 1 } }
hr1.deep_stringify_keys!
p hr1

hr2 = { "a" => { b: { c: 1 } } }
hr2.deep_stringify_keys!
p hr2

# Self-referential splat array and recursive yield block parameter
def splat_cycle(flag)
  a = flag ? [{ b: 1 }] : "s"
  a = [*a, "t"]
  tag_hash!(a.first)
end
p splat_cycle(true)

def feed_recursive(x, n)
  yield(x)
  feed_recursive(x, n - 1) { |y| yield(y) } if n > 0
end
h_rec = { a: 1 }
feed_recursive(h_rec, 1) { |z| z["k"] = 1 if z.is_a?(Hash) }
feed_recursive("s", 0) { |z| z }
p h_rec

