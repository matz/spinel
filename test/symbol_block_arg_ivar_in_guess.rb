# The Symbol an ivar holds where a guessed call (`r[...]` on a Hash or an
# Outer) wrote it from its parameter: each call's argument, not only the
# first one followed (`:downcase` was left out and sent as a raw Symbol).
class Outer
  def [](v)
    @x = v
    @x
  end
end
r = [1].empty? ? {} : Outer.new
up = [1].empty?
p ["Ab"].map(&(up ? r[:upcase] : r[:downcase]))
p ["Ab"].map(&(!up ? r[:upcase] : r[:downcase]))
