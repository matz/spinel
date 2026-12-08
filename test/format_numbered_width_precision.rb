# A numbered reference after the width and precision (`%*1$.*2$3$d`):
# the conversion takes the numbered argument, the star ones theirs.
p("%*1$.*2$3$d" % [10, 5, 1])
p("%*1$.*2$3$d" % [-10, 5, 1])
p("%-*1$.*2$3$d" % [10, 5, 1])
p("%*1$.*2$3$d" % [10, -5, 1])
p("%*1$2$s|" % [6, "ab"])
p(format("%-*1$.*2$3$d|", 8, 3, 7))
args = [12, 4, 42]
p("%*1$.*2$3$x" % args)
p("%2$s %1$s" % ["a", "b"])
begin
  "%*1$.*2$d" % [10, 5, 1]
rescue ArgumentError => e
  puts e.message
end
begin
  "%s %2$s" % ["a", "b"]
rescue ArgumentError => e
  puts e.message
end
begin
  format("%s %s %3$s", 1, 2, 3)
rescue ArgumentError => e
  puts e.message
end
