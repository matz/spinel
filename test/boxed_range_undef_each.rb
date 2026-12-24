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
  t("first") { x.first }
  t("last") { x.last }
  t("map") { x.map { |v| v } }
  t("select") { x.select { |v| v > 1 } }
  t("sort") { x.sort }
  t("min") { x.min }
  t("reduce") { x.reduce(:+) }
  t("inject") { x.inject { |a, b| a + b } }
  t("entries") { x.entries }
end
walk([(1..3), 2.5][0])
walk([[4, 5], 2.5, 1..3][0])

# an argument with an effect is evaluated once
def told(v) = (puts "arg"; v)
def summed(x)
  t("sum(1)") { x.sum(told(1)) }
  t("sum(0.5)") { x.sum(told(0.5)) }
end
summed([1..3, 2.5][0])
summed([[1, 2, 3], 2.5][0])
