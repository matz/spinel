# The size of a Numeric#step whose step is no number raises, as its walk does.
def b(x) = [x, 1][0]
def t(n)
  r = yield
  puts "#{n}: #{r.inspect}"
rescue ArgumentError, TypeError => e
  puts "#{n}: #{e.class}: #{e.message}"
end
class Plain; end

t("literal") { 1.step(5, "a").size }
t("by") { 1.step(by: "a", to: 5).size }
t("no limit") { 1.step(by: "a").size }
t("boxed") { 1.step(5, b("a")).size }
t("Float") { 1.0.step(5.0, "a").size }
t("Symbol") { 1.step(5, :a).size }
t("Array") { 1.step(5, [1]).size }
t("true") { 1.step(5, true).size }
t("object") { 1.step(5, Plain.new).size }
t("Array walk") { 1.step(5, [1]).to_a }
t("true walk") { 1.step(5, true).next }

# so does the size of one made over it
s = 1.step(5, "a")
p s
t("with_index") { s.with_index.size }
t("each_with_index") { s.each_with_index.size }
t("each_slice") { s.each_slice(2).size }
t("each_cons") { s.each_cons(2).size }
t("cycle") { s.cycle.size }
t("cycle(2)") { s.cycle(2).size }
t("with_object") { s.with_object([]).size }
t("map") { s.map.size }
t("reverse_each") { s.reverse_each.size }

# a Range's step has no size, and a step that is a number counts
t("Range") { (1..5).step("a").size }
t("nil") { 1.step(5, nil).size }
t("number") { 1.step(5, 2).size }
