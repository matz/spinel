# String#% with a Hash, a Range or a Regexp for its argument: a format the run
# makes, and one with no named reference.
h = {a: "x", b: 2}
p "v=%{a} %<b>05d" % h
f = "x=%{a}"
p f % h
p "plain" % h
s = {"a" => 1}
p "plain %s" % s, "%p|" % s, "%s %s" % [s, 1]
p "x" % /l/, "%s" % /l/, "%s|%p" % [(1..2), 3], "%s" % (1..2)
def sfo_tpl(t, vars) = t % vars
p sfo_tpl("%{n} is %<age>3d", {n: "bob", age: 7}), sfo_tpl("%-6{n}|", {n: "al"})
i = {1 => 2}
p "%s" % i
begin
  p "%{zz}" % h
rescue KeyError => e
  p e.message
end
