# with_index { } over a stored blockless Hash#transform_values or transform_keys answers a new Hash.
def nm(s) = s + ""
def t(l)
  r = yield
  puts "#{l} #{r.inspect}"
rescue NotImplementedError, StandardError => e
  puts "#{l} #{e.class}: #{e.message}"
end
H = {"a" => :x, "b" => :y}
e = H.transform_values
t("i") { [e.inspect, e.size] }
t("a") { e.with_index { |_v, i| i } }
t("b") { e.with_index(3) { |v, i| [v, i] } }
t("c") { e.each_with_index { |v, i| i } }
t("d") { e.each { |v| v.to_s } }
t("e") { e.with_object([]) { |v, m| m << v } }
t("f") { e.next }
t("g") { e.to_a }
def mk(h) = h.transform_values
x = {1 => [2], 3 => [4]}
t("a") { mk(x).with_index { |v, i| v + [i] } }
t("b") { mk({}).with_index { |v, i| i } }
t("c") { mk(x).with_index { |v, i| break :out if i == 1; i } }
t("d") { x }
h = {"a" => "x" + "y", "b" => 2.5, "c" => nil, "d" => [1], "e" => 2**70}
t("v") { e = h.transform_values; e.with_index { |v, i| [v, i] } }
t("k") { e = h.transform_keys; e.with_index { |v, i| v + i.to_s } }
n = {1 => 0.0 / 0.0, 2 => 1.5}
t("n") { e = n.transform_values; e.with_index { |v, i| i } }
s = {a: "p" + "q", b: "r"}
t("s") { e = s.transform_values; e.with_index(1) { |v, i| v * i } }
t("s") { e = s.transform_keys; e.with_index(1) { |v, i| "#{v}#{i}" } }
t("m") { e = h.transform_values; e.with_index { |v, i| h["zz"] = 1 if i == 9; i } }
H2 = {"a" => :x, "b" => :y}
e = H2.transform_keys
t("i") { [e.inspect, e.size] }
t("a") { e.with_index { |_v, i| i } }
t("b") { e.with_index(3) { |v, i| [v, i] } }
t("c") { e.each_with_index { |v, i| 0 } }
t("d") { e.each { |v| v + "z" } }
i = {"a" => 1}.compare_by_identity
f = i.transform_values
t("i") { f.with_index { |v, j| v }.compare_by_identity? }
