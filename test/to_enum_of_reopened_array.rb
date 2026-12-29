# to_enum of a reopened Array and enum_for of a reopened Hash, on typed and boxed values.
def nm(s) = s + ""
def t(l)
  r = yield
  puts "#{l} #{r.inspect}"
rescue NotImplementedError, StandardError => e
  puts "#{l} #{e.class}: #{e.message}"
end
class Array; def to_enum(*a) = [:arr, a]; end
class Hash; def enum_for(*a) = [:hsh, a]; end
[[1], {a: 1}, 1..2].each { |v| t("n") { r = v.to_enum(:each); r.is_a?(Array) ? r : r.to_a } }
[[1], {a: 1}, 1..2].each { |v| t("n") { r = v.enum_for(:each); r.is_a?(Array) ? r : r.to_a } }
t("d") { [1].to_enum(:each) }
t("d") { {b: 2}.enum_for }
t("d") { [1, 2].each.next }
t("d") { [5, 6].map.with_index { |x, i| x * i } }
