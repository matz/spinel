# A `**` operand of Data#with is expanded where it stands, before a later
# argument runs, so a change the later argument makes to the Hash is not in
# the copy, on a receiver whose class the compiler knows and on a boxed one;
# a `**` after the argument carries the change, as in CRuby.
F = Data.define(:x, :y)
f = F.new(x: 1, y: 2)
g = { x: 1 }
begin
  p f.with(**g, y: (g[:x] = 9))
rescue ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message}"
end
g = { x: 1 }
begin
  p f.with(y: (g[:x] = 9), **g)
rescue ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message}"
end
list = [F.new(x: 1, y: 2), 0]
g = { x: 1 }
begin
  p list[0].with(**g, y: (g[:x] = 9))
rescue ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message}"
end
