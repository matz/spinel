# A Proc, a Method or the method's own block handed to scan or match with `&`
# is called for each match.
re = /\d/
pr = proc { |m| print "<", m, ">" }
p "a1b2".scan(re, &pr)
p "a1b2".scan(/\d/, &pr)
p "a1b2".scan("1", &pr)
p re.match("a1", &pr)
p re.match("a1", &proc { |m| m[0] * 2 })
p "a1".match(re, &proc { |m| m[0] * 4 })

def show(m) = print("[", m, "]")
p "a1b2".scan(/\d/, &method(:show))
shown = method(:show)
p "a1b2".match(/\d/, &shown)

def scan(s, pat, &b) = s.scan(pat, &b)
def match(s, pat, &b) = s.match(pat, &b)
def rmatch(pat, s, &b) = pat.match(s, &b)

r = []
p scan("a1b2", re) { |m| r << m }, r
p scan("a1b2", re)
p scan("a1b2", /(\d)/)
p scan("a1b2", "b")
p match("a1", re) { |m| m[0] + "s" }
p match("a1", re)
p rmatch(re, "a1") { |m| m[0] + "?" }
p rmatch(re, "xx") { |m| 9 }
p rmatch(re, "a1")

r = []
scan("a1b2", /([a-z])(\d)/) { |a, b| r << b + a }
"a1b2".scan(/([a-z])(\d)/, &->(x) { r << x })
p r

p scan("a1b2", re) { |m| break "brk #{m}" }

def outer(s)
  scan(s, /\d/) { |m| return "ret #{m}" }
  "after"
end
p outer("a1")

def keep(s, pat, &b)
  held = b
  [s.scan(pat, &b), held.class]
end
r = []
p keep("a1b2", re) { |m| r << m }, r

def anon(s, pat, &) = s.scan(pat, &)
r = []
anon("a1b2", re) { |m| r << m }
p r

# a position on a boxed String is kept
s = ["a1b2", 1][0]
p s.match(/a/, 1, &pr)
