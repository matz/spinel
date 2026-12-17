# printf whose format is a splat's first element: as a statement, on an IO,
# and through a dynamic send that names it
class R
  def up(s) = s.upcase
end
r = R.new
[["printf", ["%d-%s\n", 5, "x"]], ["up", ["y"]], ["printf", []]].each do |name, args|
  p r.send(name, *args)
end
a = ["%d-%s\n", 5, "x"]
printf(*a)
printf(*[])
printf(*["%s|%s\n"], 1, 2)
p((format(*["<%s>", 1])))
$stdout.printf(*a)
begin
  none = []
  $stdout.printf(*none)
rescue ArgumentError => e
  p e.message
end
