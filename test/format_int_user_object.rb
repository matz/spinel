# format's Integer directives (%d %i %u %x %o %b %c) and a `*` width or
# precision take a program object through its conversions, as CRuby does:
# Integer()'s (#to_int, then #to_i) for %d and its kin, #to_int for %c and *
class Three
  def to_int = 3
end

class Four
  def to_i = 4
end

class Big
  def to_int = 2**70
end

class Cp
  def to_int = 66
end

p "%d" % Three.new
p format("%d", Four.new)
p format("%05d|%x|%o|%b|%i|%u", Three.new, Cp.new, Cp.new, Three.new, Four.new, Three.new)
p format("%+d", [Three.new, 1][0])
p "%d" % [Three.new]
p format("%d", Big.new)
p format("%c", Cp.new)
p format("%*d|", Three.new, 1)
p format("%-*d|", Three.new, 1)
p format("%.*f", Three.new, 1.0)
[nil, "3", Object.new].each do |w|
  begin
    format("%*d", w, 1)
  rescue TypeError => e
    p e.message
  end
end
begin
  format("%d", Object.new)
rescue TypeError => e
  p e.message
end
