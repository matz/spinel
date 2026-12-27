# split by a Regexp in a variable sets the $~ of its own method. The $~ of
# the caller stays, also where the method yields or names split at run time.
def plain(r, s) = s.split(r)
def limit(r, s) = s.split(r, 2)
def safe(r, s) = s&.split(r)
def sent(r, s) = s.send(:split, r)
def sent2(r, s) = s.__send__(:split, r, 2)
def named(r, s) = s.public_send("tilps".reverse, r)
def meth(r, s) = s.method(:split).call(r)
def mapped(r, s) = [s].map { |x| x.split(r) }
def lined(r, s) = s.each_line(chomp: true).map { |l| l.split(r, 2) }
def block(r, s) = s.split(r) { |x| x }
def made(r, s) = proc { s.split(r) }.call
%i[plain limit safe sent sent2 named meth mapped lined block made].each do |m|
  "zq" =~ /q/
  r = send(m, /b/, "abc")
  p [m, r, $~]
end

def yields(r, s)
  yield
  s.split(r)
end
def hands(r, s) = yield(s.split(r))
def calls(r, s, &b)
  b.call
  s.split(r, 2)
end
def match_first
  "zq" =~ /q/
  yields(/b/, "abc") { 1 }
  p $~
  hands(/b/, "abc") { |x| p x, $~ }
  p $~
  calls(/b/, "abc") { "xk" =~ /k/ }
  p $~
end
match_first

# the method itself reads the match of its split
def own(r, s) = [s.split(r, 2), $~ && $~[0]]
def own_yields(r, s)
  yield
  [s.split(r, 2), $~ && $~[0]]
end
"zq" =~ /q/
p own(/b/, "abc"), own_yields(/b/, "abc") { 1 }, $~[0]

# at the top level, and in its blocks
["a,b"].each { |x| x.split(/,/) }
p $~
["a,b"].each { |x| x.split(/,/, 2) }
p $~
def left(s, r, *l)
  "zq" =~ /q/
  s.split(r, *l)
  $~ && [$~[0], $~.pre_match]
end
["", "a", "a,b", "a,,b,", "aébé,c", "a b"].each do |s|
  [/,/, //, /(,)/, /x*/, /\z/, /é/, / /].each { |r| p [s, r, left(s, r), [-1, 1, 2, 3].map { |l| left(s, r, l) }] }
end
