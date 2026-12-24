# A Range held with values of other types is asked for the #each that the program undefines, as a Range known by its
# type is. The other values of the same call keep their own answers.
def t(label)
  puts "#{label} #{yield.inspect}"
rescue NoMethodError, ArgumentError => e
  puts "#{label} #{e.class}: #{e.message}"
end

early = ARGV.empty? ? (1..3) : "s"
p early.first(1)
p early.map { |v| v }
p early.last(2)

class Range
  undef each
end

p((t("receiver expression") { (ARGV.empty? ? (1..3) : "s").first(1) }))

def walk(x)
  t("first(1)") { x.first(1) }
  t("first(0)") { x.first(0) }
  t("first(-1)") { x.first(-1) }
  t("first") { x.first }
  t("last(1)") { x.last(1) }
  t("last") { x.last }
  t("map") { x.map { |v| v } }
  t("select") { x.select { |v| v > 1 } }
  t("sort") { x.sort }
  t("min") { x.min }
  t("min(1)") { x.min(1) }
  t("reduce") { x.reduce(:+) }
  t("inject") { x.inject { |a, b| a + b } }
  t("tally") { x.tally }
  t("entries") { x.entries }
  t("take_while") { x.take_while { |v| v < 2 } }
  t("drop_while") { x.drop_while { |v| v < 2 } }
  t("drop(1)") { x.drop(1) }
  t("each_with_object") { x.each_with_object([]) { |v, m| m << v } }
  t("minmax_by") { x.minmax_by { |v| -v } }
  t("cycle(2)") { x.cycle(2) { |v| v } }
end
walk([(1..3), 2.5][0])
walk([[4, 5], 2.5, 1..3][0])

t("each") { [(1..3), 2.5][0].each { |v| p v } }
