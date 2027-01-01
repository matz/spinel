# An argument of a script for a method of the kernel (FxKinds,
# test/kernel/app.rb) whose calls in the kernel pass another kind: the
# method takes the value itself, not what its bits read as in the other.

def t = (yield rescue $!.class)
VALUES = [:id, "id", 3, nil, String, 1.5, [1], 1..2, true, false, /a/]

p FxKinds.warm
h = FxKinds.by_name
p h[:id], h["id"], h.fetch("id"), h.key?("id"), h.key?(:no)
VALUES.each_with_index do |x, i|
  p [x, t { h[x] = i.to_s }, t { h[x] }, t { h.store(x, "s") }, t { h.fetch(x) }, t { h.fetch(x, 1) }, t { h.key?(x) }]
end

h = FxKinds.by_text
p VALUES.map { |x| [t { h[x] }, t { h.key?(x) }] }
h = FxKinds.by_class
p VALUES.map { |x| t { h[x] } }
r = FxKinds.row
p VALUES.map { |x| [t { r[x] }, t { r.include?(x) }] }
s = FxKinds.text
p VALUES.map { |x| t { s[x] } }

k = FxKinds.new
VALUES.each do |x|
  p [t { k.sym(x) }, t { k.cls(x) }, t { k.range(x) }, t { k.regexp(x) }, t { k.flag(x) }, t { k.plain_flag(x) }]
  p [t { k.key(x: x) }, t { k.key_default(x: x) }, t { k.block(x) { |v| v } }, t { FxKinds.sym(x) }]
end
