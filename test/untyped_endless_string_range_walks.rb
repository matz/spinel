# a Range of Symbols or Strings that turns out endless, held as a value of no known type, is walked until the
# block leaves; first(n) and take(n) read n members, and the other Ranges answer as they did
def t(n)
  puts "#{n}: #{yield.inspect}"
rescue => e
  puts "#{n}: #{e.class} #{e.message}"
end
def walks(r)
  t("each") { r.each { |x| break x if x > :c } }
  t("map") { r.map { |x| break x if x > :c; x } }
  t("select") { r.select { |x| break x if x > :c; x > :a } }
  t("slice") { r.each_slice(2) { |x| break x if x[0] > :b } }
  t("cons") { r.each_cons(2) { |x| break x if x[0] > :b } }
  t("inject") { r.inject { |x, y| break x if y > :c; y } }
  t("with_index") { r.each_with_index { |x, i| break [x, i] if x > :c } }
  t("object") { r.each_with_object([]) { |x, m| break m if x > :c; m << x } }
  t("find") { r.find { |x| x > :b } }
  t("take_while") { r.take_while { |x| x < :c } }
  t("sort_by") { r.sort_by { |x| break x if x > :c; x } }
  t("group_by") { r.group_by { |x| break x if x > :c; x < :b } }
  t("zip") { r.zip([1]) { |x| break x if x[0] > :c } }
  t("sum") { r.sum(0) { |x| break x if x > :c; 1 } }
  t("first") { r.first(2) }
  t("lazy") { r.lazy.map { |x| x }.first(2) }
end
walks(:a..(ARGV.empty? ? nil : :c))
walks(:a..(ARGV.empty? ? :c : nil))
rs = [(:a..), ("a"..), (:a..:d), "a"..."d", (1..), 1..4, (1.5..), (nil..nil), 1.5..2.5, 4..1, [1, 2]]
rs.each_with_index do |r, i|
  t("#{i} slice") { r.each_slice(2) { |x| break x if x.size > 2 || x[1] == :d || x[1] == "d" || x[1] == 4 } }
  t("#{i} cons") { r.each_cons(2) { |x| break x if x[1] == :c || x[1] == "c" || x[1] == 3 } }
  t("#{i} map") { r.map { |x| break x if x == :d || x == "d" || x == 4; x } }
  t("#{i} select") { r.is_a?(Range) && (r.begin.nil? || r.begin.is_a?(Float)) ? 0 : r.select { |x| break x if x == :d || x == "d" || x == 4; x } }
  t("#{i} sort_by") { r.sort_by { |x| break x if x == :d || x == "d" || x == 4; x } }
  t("#{i} zip") { r.zip([1]) { |x| break x if x[0] == :d || x[0] == "d" || x[0] == 4 } }
  t("#{i} sum") { r.sum { |x| break x if x == :d || x == "d" || x == 4; 0.1 } }
  t("#{i} uniq") { r.uniq { |x| break x if x == :d || x == "d" || x == 4; 1 } }
  t("#{i} first") { r.first(2) }
  t("#{i} first0") { r.first(0) }
  t("#{i} first-1") { r.first(-1) }
  t("#{i} take") { r.take(2) }
end
class Steps < Range
  def each_slice(n) = "own #{n}"
end
[Steps.new(1, 3), (:a..)].each { |r| t("own") { r.each_slice(2) { |x| break x } } }
class Named
  def sum = "sum"
end
[[1], (1..), Named.new].each { |e| t("named") { e.sum { |x| break -x if x > 2; x } } }

# (a splat that turns out empty)
none = ARGV.dup
splatted = ["a"..(ARGV.empty? ? nil : "c"), 3][ARGV.size]
p splatted.inject(*none) { |a, b| break [a, b] }
one = ARGV.empty? ? [2] : []
p splatted.each_slice(*one) { |x| break x }
p splatted.inject(*one) { |a, b| break [a, b] }

# a Symbol's name is read past a NUL, and the empty String, which has no successor, is the only member
def firsts(r) = r.first(2)
def picked(r) = r.select { |x| true }
def named(r) = r.map { |x| break [x, x.size] if x.size > 2; x.to_s + "!" }
[Range.new("a\0b".to_sym, nil), Range.new("a\0b", nil), (""..), (:""..), ["b"]].each { |r| p firsts(r), named(r) }
[(""..), (:""..), [1]].each { |r| p picked(r) }
