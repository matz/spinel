# `$~` as split by a Regexp and a Method's call of a builtin leave it.
def show(label, value, match) = puts("#{label}: #{value.inspect} #{match.inspect}")

# a Method of a builtin
show "Method#call", "a1".method(:match).call(/([a-z])(\d)/)[2], $~ && $~[0]
show "Method#call misses", "zz".method(:=~).call(/([a-z])(\d)/), $~ && $~[0]

# split: each field comes with the match its search left
def fields(s, re, limit = 0)
  "q9" =~ /q/
  seen = []
  s.split(re, limit) { |x| seen << [x, $~ && $~[0]] }
  show "split block", seen, $~ && $~[0]
  "q9" =~ /q/
  show "split", s.split(re, limit), $~ && $~[0]
end
fields("a1b2c", /\d/)
fields("a1b2c", /(\d)/)
fields("a1b2c", /\d/, 2)
fields("a1b2c", /\d/, 1)
fields("a11b", /\d/)
fields("a1b2", /\d/)
fields("a1b2", /\d/, -1)
fields("abc", //)
fields("ab", /x*/)
fields("a b", / /)
fields("", /\d/)
r = []
"a1b2".split(/\d/) { |x| x =~ /[ab]/; r << $~[0] }
show "split, own match", r, $~ && $~[0]
show "split, break", "a1b2".split(/\d/) { break $~[0] }, $~ && $~[0]

# the match a method makes this way stays its own
def halves(s) = s.split(/,/, 2)
def called(s) = s.method(:match).call(/\d/)[0]
"q9" =~ /q/
show "in methods", [halves("a,b"), called("x7")], $~ && $~[0]

# the match's subject and what stands around it, at each field
s = "a1bé2c"
s.split(/\d/) { |x| p [x, $~ && [$~[0], $~.string, $~.pre_match, $~.post_match]] }

# a Method as a method's block keeps its match; called, it leaves it
def yielded(x) = yield(x)
def handed(x, &b) = b.call(x)
def blocks(m)
  "q9" =~ /q/
  ["a1"].map(&m)
  seen = [$~[0]]
  ["a1"].each(&m)
  seen << $~[0]
  ["a1"].any?(&m)
  seen << $~[0]
  { "a1" => 1 }.each_key(&m)
  seen << $~[0]
  yielded("a1", &m)
  seen << $~[0]
  handed("a1", &m)
  seen << $~[0]
  lambda(&m).call("a1")
  seen << $~[0]
  m === "a1"
  seen << $~[0]
  m["b2"]
  seen << $~[0]
end
p blocks(/\d/.method(:=~))
"q9" =~ /q/
["a1"].map(&/\d/.method(:=~))
p $~[0]
