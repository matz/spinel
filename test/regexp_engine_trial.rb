# A pattern the Pike VM can run is tried with the backtracker first, within a
# step budget, and searched again with the Pike VM when the trial runs out.
# The limits the trial reaches are never the search's answer.

# A subject longer than the backtracker's stack limit.
N = 65536

# (a|b)* over N a's holds a choice point per byte, past the stack limit
re = /(a|b)*c/
m = re.match("a" * N + "c")
p m.begin(0), m[1]
m = re.match("a" * N + "xc")
p m.begin(0) == N + 1, m[1]
# the same pattern still answers a short subject after the fallback
p re.match("xabc").to_a

# The trial and the Pike VM answer the same captures
pad = "-" * (2 * N) + "?!"
[
  ['(x|xy)(z|yzw)(w*)', ["xyzw", "xyzwww", "xzw"]],
  ['(\w+)\s+(\w+)?', ["xy zz", "x  ", "z x y"]],
  ['((x)|y)+', ["xyxy", "yx", "yyy"]],
  ['(x+)(y*)(x*)', ["xxyyxx", "yx", "zx"]],
  ['(?:(x)|(y)|(z))+', ["xyz", "zyx", "zz"]],
  ['(x{1,3})(x{0,2})y', ["xxxxxy", "xy", "xxxy"]],
  ['^(\w+)$|(z)', ["xy\nz", "zz", "x y"]],
].each do |src, subjects|
  # The second alternative makes the trial run out on `pad`, which leaves
  # `piked` with the Pike VM alone; `tried` has not met it.
  whole = "#{src}|(?:-|=)*!"
  piked = Regexp.new(whole)
  p piked.match(pad).begin(0) == 2 * N + 1
  subjects.each do |s|
    a = piked.match(s)&.to_a
    b = Regexp.new(whole).match(s)&.to_a
    p [src, s, a, a == b]
  end
end

# A nested quantifier: exponential for a backtracker, linear for the Pike VM
p(/(x+x+)+y/ =~ "x" * 40 + "zy")
p(/(x|x)*y/ =~ "x" * 40 + "zy")
p(/(x+x+)+y/ =~ "x" * 40 + "zxxy")

# Held in a variable and searched in a loop: the run that falls back once
# keeps answering the same
pats = [/(a+)+b/, /(a|a)*b/, /(\w+\s?)*:/]
subj = ["a" * 30 + "cb", "a" * 30 + "cb", "abc def " * 4 + "!:"]
pats.each_with_index do |r, i|
  res = []
  3.times { res << (r =~ subj[i]) }
  p res
end

# The issue's shape: three captures on a short line
input = "Name: abcdefghij\nStart: 123456789\nLength: 16\n"
re = /Name: (\w+)\s+Start: ([1-9]\d*)\s+Length: (\d+)/
m = re.match(input)
p m.to_a, m.begin(1), m.end(3), $~ == m, $1, $3
p m[1].frozen?, m[1].encoding

# An empty iteration that changed the state of a capture goes round once
# more, in the Pike VM as in the backtracker (Onigmo's NULL_CHECK_MEMST)
[
  ['(?:^()|..)+$', "ab"],
  ['(^()|..)+$', "ab"],
  ['(?:(^|^\b)?|b)*$', "b"],
  ['(b(b?)+|b?)*$', "bb"],
  ['(b(b?)+)*$', "bb"],
  ['(b()+)*$', "bb"],
].each do |src, s|
  whole = "#{src}|(?:-|=)*!"
  piked = Regexp.new(whole)
  piked.match(pad)
  a = piked.match(s).to_a
  p [src, s, a, a == Regexp.new(whole).match(s).to_a]
end
