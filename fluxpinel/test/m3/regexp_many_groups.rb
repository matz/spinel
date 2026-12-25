# Each reader of a match with more than 31 groups
def callee(re, s, n) = (s =~ re; $~[n])
[31, 32, 40, 1000].each do |n|
  re = Regexp.new("(.)" * n)
  s = (0...n).map { |i| (97 + i % 26).chr }.join
  two = s + s.upcase
  last = Regexp.new((["x"] * (n - 1)).map { |c| "(#{c})" }.join("|") + "|(z)")
  m = re.match(s + "tail")
  p [m.size, m[n], m[-1], m.begin(n), m.end(n), m.offset(n), m.pre_match, m.post_match, m.captures.size, m.values_at(0, n).last]
  s =~ re
  p [$1, $9, $~[n], $+, $~.size]
  r = two.gsub(re, s => "A", s.upcase => "B")
  p [r, $~[n], $~.size]
  r = two.sub(re, s => "A")
  p [r[0, 3], $~[n], $~.size]
  p [two.gsub(re, "<\\1>"), $~[n]]
  p two.gsub(re) { $~[n] + $1 }
  p $~[n]
  p two.sub(re) { $~[n] + $1 }[0, 4]
  x = two.dup
  x.gsub!(re) { $~[n] }
  p x
  a = []
  two.scan(re) { |g| a << g.last << g.size << $~[n] }
  p a, $~[n]
  two.scan(re).each_with_index { |g, i| p [g.size, g.last, i] }
  p two.split(re).size, two.index(re, 1), $~[n], two.rindex(re), $~[n]
  p "azbz".gsub(last) { $~[n] ? "[#{$~[n]}]" : "?" }
  nr = Regexp.new((1..n).map { |i| "(?<g#{i}>.)" }.join)
  m = nr.match(s)
  p [m["g#{n}"], m["g1"], m.names.size, m.named_captures.size, m.named_captures["g#{n}"]]
  "q" =~ /(q)/
  p callee(re, s, n), $1
  t = Thread.new { two.swapcase =~ re; $~[n] }
  p t.value
end
require "strscan"
class Sub < StringScanner
  attr_accessor :extra
  def initialize(str)
    super
    @extra = "kept"
  end
end
[31, 32, 40, 1000].each do |n|
  re = Regexp.new("(.)" * n)
  s = (0...n).map { |i| (97 + i % 26).chr }.join
  two = s + s.upcase
  nr = Regexp.new((1..n).map { |i| "(?<g#{i}>.)" }.join)
  ss = StringScanner.new(two)
  p ss.scan(re).size, ss[n], ss[-1], ss[0].size, ss.size, ss.captures.size, ss.captures.last, ss.values_at(1, n), ss.matched_size, ss.pre_match, ss.post_match.size
  d = ss.dup
  p ss.scan(re).size, ss[n], d[n], d.size, d.captures.last
  p d.scan(/(.)/), d[1], d.size, d.captures, ss[n]
  p d.scan(re), d[1]
  ss.reset
  p ss.scan_until(re).size, ss[n]
  p ss.unscan.pos, ss.check(re).size, ss[n]
  p ss.getch, ss[n]
  p ss.scan("b"), ss[0]
  p ss.scan(/(.)(.)/), ss[2], ss.size
  ns = StringScanner.new(s)
  ns.scan(nr)
  p ns["g#{n}"], ns["g1"], ns.named_captures.size, ns.named_captures["g#{n}"]
  u = Sub.new(two)
  u.scan(re)
  p u[n], u.extra, u.size
  keep = (1..20).map { |i| q = StringScanner.new(two); q.scan(re); q }
  GC.start
  p keep.map { |q| q[n] }.uniq, keep.map { |q| q.captures.size }.uniq
end

# the match that gsub keeps for the end is held while the block allocates
[31, 32, 300].each do |n|
  re = Regexp.new("(.)" * n)
  s = "a" * n * 3
  r = [s.gsub(re) { $~[n] + "." }, s.gsub(re) { |m| m[0] * 2 }, s.gsub(re) { $~.captures.size.to_s }, s.sub(re) { $~[n] * 3 }.size]
  p r.map { |x| x.is_a?(String) ? x[0, 12] : x }, $~[n], $~.size
  x = s.dup
  x.gsub!(re) { [$1, $~[n]].join }
  a = []
  s.scan(re) { |g| a << g.last + $~[n] }
  p x, a, $~[n], s.gsub(re, s[0, n] => "h"), $~[n]
end
# a number whose first three digits are an octal escape past \177 is no group
%w[100 178 199 200 256 300 378 400 480 500 777 999 1000].each do |d|
  s = (0...1000).map { |i| (97 + i % 26).chr }.join
  m = Regexp.new("(.)" * 1000 + "\\#{d}").match(s + s[d.to_i - 1])
  puts "#{d} #{m && m.end(0)}"
rescue RegexpError => e
  puts "#{d} #{e.message[/\A[^:]*/]}"
end
