# Regexp.new's keywords are no options argument.
p Regexp.new("a", timeout: nil), Regexp.new("a", timeout: nil).options
p Regexp.new("a", Regexp::EXTENDED, timeout: nil), Regexp.new("a", true, timeout: nil)
p Regexp.compile("a", timeout: nil), Regexp.new(/a/m, timeout: nil)
[/a/m, "b"].each { |v| p Regexp.new(v, timeout: nil) }
p Regexp.new("a", {timeout: 1})

h = {timeout: nil}
p Regexp.new("a", **h)
h = {}
p Regexp.new("a", **h)
a = ["a", Regexp::MULTILINE]
p Regexp.new(*a, timeout: nil)

def src = (puts "src"; "a")
def opts = (puts "opts"; 1)
def limit = (puts "limit"; nil)
p Regexp.new(src, opts, timeout: limit)

p((Regexp.new("a", foo: 1) rescue [$!.class, $!.message]))
p((Regexp.new("a", timeout: nil, foo: 1, bar: 2) rescue $!.message))
p((Regexp.new("a", "timeout" => 1) rescue $!.message))

# a timeout is ignored; the pattern takes no flag from it
p Regexp.new("a", timeout: 1.0), Regexp.new("a", Regexp::EXTENDED, timeout: 2)
