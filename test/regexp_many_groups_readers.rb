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
