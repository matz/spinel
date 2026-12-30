# A String Range known to be endless only as the program runs is walked until
# the block leaves, and one with an end answers what it did.
def t(n)
  puts "#{n}: #{yield.inspect}"
rescue => e
  puts "#{n}: #{e.class} #{e.message}"
end
def walks(r)
  t("slice") { r.each_slice(2) { |x| break x if x[0] > "b" } }
  t("cons") { r.each_cons(2) { |x| break x if x[0] > "b" } }
  t("inject") { r.inject { |x, y| break x if y > "c"; x + y } }
  t("inject arg") { r.inject("-") { |x, y| break x if y > "c"; x + y } }
  t("map") { r.map { |x| break x if x > "c"; x * 2 } }
  t("select") { r.select { |x| break x if x > "c"; x > "a" } }
  t("reject") { r.reject { |x| break x if x > "c"; x > "a" } }
  t("filter_map") { r.filter_map { |x| break x if x > "c"; x > "a" && x } }
  t("sum") { r.sum("") { |x| break x if x > "c"; x } }
  t("zip") { r.zip([1]) { |x| break x if x[0] > "c" } }
  t("object") { r.each_with_object([]) { |x, m| break m if x > "c"; m << x } }
  t("sort_by") { r.sort_by { |x| break x if x > "c"; -x.ord } }
  t("group_by") { r.group_by { |x| break x if x > "c"; x < "b" } }
  t("flat_map") { r.flat_map { |x| break x if x > "c"; [x, x] } }
  t("partition") { r.partition { |x| break x if x > "c"; x < "b" } }
  t("min_by") { r.min_by { |x| break x if x > "c"; -x.ord } }
  t("max_by") { r.max_by(2) { |x| break x if x > "c"; x } }
  t("minmax_by") { r.minmax_by { |x| break x if x > "c"; x } }
  t("uniq") { r.uniq { |x| break x if x > "c"; x.ord / 2 } }
end
def first_past(r) = r.map { |x| return x if x > "b"; x }
[("a"..(ARGV.empty? ? nil : "c")), ("a"..(ARGV.empty? ? "c" : nil))].each { |r| walks(r) }
r = "a"..(ARGV.empty? ? nil : "c")
walks(r)
p first_past(r), first_past("a"..(ARGV.empty? ? "b" : nil))
t("size 0") { r.each_slice(0) { |x| break x } }
t("size -1") { r.each_cons(-1) { |x| break x } }
mk = -> { puts "made"; "x"..(ARGV.empty? ? nil : "z") }
t("once") { mk.call.each_slice(2) { |x| break x } }
mk.call.map { |x| break if x > "y" }
g = Enumerator.new { |y| k = 0; loop { y << k; k += 1 } }
t("enumerator size 0") { g.each_slice(0) { |x| break x } }
t("enumerator size -1") { g.each_cons(-1) { |x| break x } }

# (zip by steps with an Array that comes as an argument)
def zip_first(r, other) = r.zip(other) { |pair| break pair }
p zip_first("a"..(ARGV.empty? ? nil : "c"), [1, 2])
p zip_first("b"..(ARGV.empty? ? nil : "c"), [3])

# (a count of arguments the method does not take raises, the members not walked)
def raises
  yield
rescue ArgumentError, RangeError
  :raised
end
open_end = "a"..(ARGV.empty? ? nil : "c")
p raises { open_end.map(1) { break :done } }
p raises { open_end.uniq(1) { break :done } }
p raises { open_end.group_by(1) { break :done } }
p raises { open_end.partition(k: 1) { break :done } }
p raises { open_end.each_with_object { break :done } }
p raises { open_end.each_slice { break :done } }
