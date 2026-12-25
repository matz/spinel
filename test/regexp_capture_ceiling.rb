# The match registers, saved frames and MatchData are sized by the pattern, so
# one with more than 31 groups matches and reads them all.
def show(n)
  re = Regexp.new("(a)" * n)
  m = re.match("a" * n)
  puts "#{n}: size=#{m.size} last=#{m[n].inspect}"
rescue RegexpError => e
  puts "#{n}: #{e.message[0, 40]}"
end

show(1)
show(15)
show(30)
show(31)
show(32)
show(40)
show(200)

# (?:...) takes no number
big = "(?:a)" * 100 + "(a)"
m = Regexp.new(big).match("a" * 101)
p [m.size, m[1]]

# and a named group counts the same way
named = (1..31).map { |i| "(?<g#{i}>a)" }.join
p Regexp.new(named).match("a" * 31).size
begin
  Regexp.new((1..32).map { |i| "(?<h#{i}>a)" }.join)
  puts "accepted"
rescue RegexpError => e
  puts e.message[0, 40]
end

def show_union(n)
  re = Regexp.new((1..n).map { |i| "(a#{i})" }.join("|"))
  m = re.match("a#{n}")
  p [m.size, m[n], m[n - 1], $~[n], re.match?("a1")]
  re =~ "xa#{n}y"
  p [$~.size, $+, $`, $~.begin(n), $~.to_a.compact]
rescue RegexpError => e
  puts e.message[0, 60]
end
[31, 32, 33, 64, 200, 1001].each { show_union(_1) }
s = (1..40).map { |i| "(#{(i % 10)})" }.join
t = "0" + "1234567890" * 4
t = "1234567890" * 4
p t =~ Regexp.new(s)
p [$1, $9, $10, $31, $32, $33, $40, $41]
def inner = "zz" =~ /(z)/
inner
p [$40, $~.size]
r = Regexp.new(s)
p t.gsub(r) { [$33, "abc" =~ /(b)/].join }
p $40
p t.scan(r).size, t.split(r).size, t.sub(r, '\1\9'), t[r, 40], t.slice(r, 33), t.index(r), t.rindex(r)
p r.match(t).to_a.size, t.match(r)&.captures&.size
named = Regexp.new((1..100).map { |i| "(?<n#{i}>#{i},)" }.join)
m = named.match((1..100).map { "#{_1}," }.join)
p m[:n100], m.named_captures.size, $~ && $~[:n64]
f = Fiber.new do
  t =~ r
  Fiber.yield $40
  Fiber.yield $40
end
p f.resume
"q" =~ /(q)/
p f.resume, $1
th = Thread.new { t =~ r; Thread.pass; $39 }
p th.value
pr = ->() { t =~ r; -> { $38 } }.call
GC.start
p pr.call

# the largest pattern accepted
wide = Regexp.new((1..10000).map { |i| "(a#{i})" }.join("|"))
p wide =~ "a1 a10000", $~.size, $1
p "a1 a10000".scan(wide).size, "a1 a10000".gsub(wide, "-"), "a1 a10000".split(wide).size

# \NN past 1000 is an octal escape and the digits after it
[1000, 1001].each do |n|
  tail = n > 1000 ? "@1" : "b"
  p Regexp.new("(b)" * n + "\\#{n}").match("b" * n + tail)&.size
end
