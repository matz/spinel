# A program's own Array#min and an undefined Array#max reach an Array literal,
# and an Enumerator keeps Enumerable's.
Item = Struct.new(:n) do
  def <=>(o) = n <=> o.n
end
def t(name)
  print name, ": ", yield.inspect, "\n"
end
a, b, c = Item.new(2), Item.new(1), Item.new(3)
v = [a, b, c]
class Array
  def min = "own"
end
t("own min") { [a, b, c].min }
t("own min, max") { [a, b, c].max }
t("own min, enumerator") { v.each.min }
class Array
  undef_method :max
end
begin
  [a, b, c].max
rescue NoMethodError => e
  puts e.message
end
