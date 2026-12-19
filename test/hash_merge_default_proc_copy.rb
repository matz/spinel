# The copy keeps the Proc and supplies itself and the actual missing key.
h = {a: 1}
rule = proc { |table, key| [table.size, key] }
h.default_proc = rule
copy = h.merge({}) { 0 }
h.default_proc = nil
p copy[:a], copy[:missing], copy["missing"], copy.default_proc.equal?(rule), h[:missing]

s = {a: 1}
s.default_proc = rule
merged = s.merge({"b" => 2})
s.default_proc = proc { |_, _| 99 }
p merged["missing"], merged[:missing], merged.default_proc.equal?(rule), s[:missing]

# A mixed-key merge copies from typed storage to a general hash.
sources = [{3 => 2}]
base = {a: 1}
fn = ->(t, k) { [t.size, k] }
base.default_proc = fn
p base.merge(sources[0]) { |_, _, v| v }.default_proc.equal?(fn)
p base.merge(sources[0]).default_proc.lambda?
p base.merge(sources[0]).default_proc.call({}, "k")

# Replacing through a boxed receiver writes the Proc back to typed storage.
target = {x: 1}
box = [target, 1][0]
box.replace(base)
p target, target[:missing], target.default_proc.equal?(fn)
