# Object's to_h beside a boxed Range or Enumerator, which has Enumerable's, and a Hash or an Array of pairs.
def nm(s) = s + ""
def t(l)
  r = yield
  puts "#{l} #{r.inspect}"
rescue NotImplementedError, StandardError => e
  puts "#{l} #{e.class}: #{e.message}"
end
class Foo; def to_h = {foo: 1}; end
class Object; def to_h = :mine; end
xs = [1..2, [[3, 4]].each, {b: 2}, 5, "s", nil]
xs.each { |v| t("h") { v.to_h } }
t("r") { (1..2).to_h }
t("e") { [[3, 4]].each.to_h }
[[[1, 2]], Foo.new, ("a".."b"), /a/].each { |v| t("o") { v.to_h } }
