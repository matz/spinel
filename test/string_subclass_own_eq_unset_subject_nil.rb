# A nil String subclass matcher matches an unset subject of another kind
# (true, Float, Symbol), which holds nil: NilClass#=== runs.
class SS < String
  def ==(o) = true
end
s = ARGV.empty? ? nil : SS.new("q")
b = true unless ARGV.empty?
f = 1.5 unless ARGV.empty?
x = :q unless ARGV.empty?
r = []
r << (case b when s then 1 else 0 end)
r << (case f when s then 1 else 0 end)
r << (case x when s then 1 else 0 end)
r << ((b in ^s) ? 1 : 0)
r << ((x in ^s) ? 1 : 0)
y = :z
r << (case y when s then 1 else 0 end)
p r
