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

# ... format and sprintf too, with keywords after the splat, and a splat that
# is empty or holds no String first
class R2
  def up(s) = s.upcase
end
r2 = R2.new
kw = { a: 1 }
[["format", ["<%{a}>"]], ["sprintf", ["[%<a>d]"]], ["up", ["y"]]].each do |name, args|
  p((r2.send(name, *args, **kw) rescue r2.send(name, *args)))
end
[["format", ["<%s>", 9]], ["sprintf", ["[%d]", 3]]].each do |name, args|
  p r2.send(name, *args)
end
p format(*["%s-%s", 1, 2])
none = []
p((format(*none) rescue $!.message))
p((format(*none) rescue $!.message))
p((sprintf(*none) rescue $!.message))
p((format(*[5]) rescue $!.message))

# a format whose to_str changes the expanded array, an empty keyword splat, and
# a NUL the format writes
class Fmt
  def initialize(a) = (@a = a)
  def to_str
    @a[1] = "new"
    "%s"
  end
end
args = [nil, "old"]
args[0] = Fmt.new(args)
p format(*args)
args2 = ["%s"]
kw = { a: 1 }
kw.clear
p((format(*args2, **kw) rescue $!.message))
a = ["a\0b"]
printf(*a.reverse)
puts
STDOUT.freeze

# the IO printf writes to the receiver as it was before its arguments ran
io = $stdout
a3 = ["%s
", "x"]
io.printf(*a3, (io = $stderr))
p io == $stderr
