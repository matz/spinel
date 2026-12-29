# to_enum and enum_for Object defines answer every value, a boxed one too.
def nm(s) = s + ""
def t(l)
  r = yield
  puts "#{l} #{r.inspect}"
rescue NotImplementedError, StandardError => e
  puts "#{l} #{e.class}: #{e.message}"
end
class Object; def to_enum(*a) = [:mine, a]; end
t("a") { [1, 2].to_enum(:map) }
[[1, 2], {a: 1}, "ab", 3, :s, nil, 1..2, 2.5].each { |v| t("b") { v.to_enum(:each) } }
[[1, 2], {a: 1}, 1..2].each { |v| t("b") { v.enum_for } }
t("a") { [1, 2].enum_for(:map) }
