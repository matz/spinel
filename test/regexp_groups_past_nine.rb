# Groups 10 and up of a match: $10, s[re, 10], Regexp.last_match(10), slice!, $+
"abcdefghijkl" =~ /(a)(b)(c)(d)(e)(f)(g)(h)(i)(j)(k)(l)/
p $1, $9, $10, $11, $12, $13
x = "abcdefghijkl".sub(/(a)(b)(c)(d)(e)(f)(g)(h)(i)(j)(k)(l)/) { $12 + $10 }
p x, defined?($10), defined?($13)
if "abcdefghijk" =~ /(a)(b)(c)(d)(e)(f)(g)(h)(i)(j)(k)?(z)?/
  p "#{$10}-#{$11}-#{$12.inspect}"
end
R = /(a)(b)(c)(d)(e)(f)(g)(h)(i)(j)(k)(l)/
S = "abcdefghijkl"
p S[R, 9], S[R, 10], S[R, 12], S[R, 13], S[R, -1], S[R, -3], S[R, -12], S[R, -13]
n = 11
p S[R, n], S.slice(R, n)
p Regexp.last_match(10), Regexp.last_match(n), Regexp.last_match(-1), Regexp.last_match(40)
x = S.dup
p x.slice!(R, 10), x
y = S.dup
y[R, 12] = "LL"
p y
S =~ R
p $+, $~[10], $~.captures.size
"abcdefghi" =~ /(a)(b)(c)(d)(e)(f)(g)(h)(i)/
p $+, $10
z = [S, 1][0]
p z[R, 11], z[R, -2]
p :abcdefghijkl[R, 10]
def m(s) = s =~ R ? [$10, $11, $12] : []
S =~ R
p m("abcdefghijkl"), $10
def other = "zz" =~ /(z)/ && $1
S =~ R
p [$10, other, $11]
p S.gsub(R) { "#{$12}#{$11}#{$10}" }
r = []
300.times { |i| s = "abcdefghi#{i}-#{i + 1}|"; r << $10 + $11 if s =~ /(a)(b)(c)(d)(e)(f)(g)(h)(i)(\d+)-(\d+)\|/ }
p r.size, r[299], r[0]
case S
when R then p $10
end
"q" =~ /x/
p $10, $+
"あいうえおかきくけこさ" =~ /(.)(.)(.)(.)(.)(.)(.)(.)(.)(.)(.)/
p $10, $11
f = Fiber.new { "zzzzzzzzzzzz" =~ /(z)(z)(z)(z)(z)(z)(z)(z)(z)(z)(z)/; Fiber.yield $11; p $10 }
S =~ R
p f.resume, $11
f.resume
p $11
def grp(n) = Regexp.new((0...n).map { |i| "(#{(97 + i % 26).chr})" }.join)
A16 = "abcdefghijklmnop"
W = /(a)(b)(c)(d)(e)(f)(g)(h)(i)(j)(k)(l)(m)(n)(o)(p)/
A16 =~ W
p $15, $16, $+, $17
p A16[W, 16], A16[W, -1], W.match(A16)[16], $16
x = A16.dup
p x.slice!(W, 16), x
"zz#{A16}" =~ W
p $16, $~[16], $~.end(16)
p A16.match?(W), A16.index(W), $16, "--#{A16}".index(W, 1), $16, A16.rindex(W), $16
p A16.sub(W) { $16 + $15 }, A16.gsub(W) { $16 }, A16.scan(W) { p $16 }
p A16.gsub(W, '\1').size
A16 =~ /(a)/
p $16, $1
p A16.start_with?(W), $16, A16.partition(W)[1], $16
case A16 when W then p $16 end
s = (0...31).map { |i| (97 + i % 26).chr }.join
s =~ grp(31)
p $26, $27, $31, $+, $~.captures.size
p s[grp(31), 31], s[grp(31), 20], Regexp.last_match(30)
p W === A16, $16
p A16.byteindex(W), $16
