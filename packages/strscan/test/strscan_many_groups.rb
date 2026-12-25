# A StringScanner keeps the groups of a pattern with more than 31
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
