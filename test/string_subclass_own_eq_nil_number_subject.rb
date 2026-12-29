# A nil String subclass matcher with its own == matches a nil subject that
# Spinel holds as an Integer or Float that can be nil.
class SS < String
  def ==(o) = true
end
s = ARGV.empty? ? nil : SS.new("q")
x = ARGV.empty? ? nil : 3
f = ARGV.empty? ? nil : 3.5
p(case x when s then 1 else 0 end)
p((x in ^s) ? 1 : 0)
p(case f when s then 1 else 0 end)
y = 3
p(case y when s then 1 else 0 end)
