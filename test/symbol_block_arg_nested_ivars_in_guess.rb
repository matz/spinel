# An ivar reached through another one, on three guessed calls: each call's own
# argument is collected, whichever call the two ivars were first followed from.
class Outer
  def [](v)
    @x = v
    @y = @x
    @y
  end
  def fetch(v) = @x
end
r = [1].empty? ? {} : Outer.new
k = ARGV.size
p ["Ab"].map(&(k == 5 ? r.fetch(:ignored) : k == 6 ? r[:upcase] : r[:downcase]))
p ["Ab"].map(&(k == 5 ? r.fetch(:ignored) : k == 6 ? r[:downcase] : r[:upcase]))
