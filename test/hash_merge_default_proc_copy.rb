# The copy keeps the Proc and supplies itself and the actual missing key.
h = {a: 1}
rule = proc { |table, key| [table.size, key] }
h.default_proc = rule
copy = h.merge(*[]) { 0 }
h.default_proc = nil
p copy[:a], copy[:missing], copy["missing"], copy.default_proc.equal?(rule), h[:missing]

s = {a: 1}
s.default_proc = rule
merged = s.merge(*[{"b" => 2}])
s.default_proc = proc { |_, _| 99 }
p merged["missing"], merged[:missing], merged.default_proc.equal?(rule), s[:missing]
