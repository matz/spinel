# String#split, lines, sub and gsub of a value in a box handed a `&b` that
# may be nil: no block, and the Array or the String
def parts(r, *a, &b) = r.split(*a, &b)
def split1(r, &b) = r.split("-", &b)
def split2(r, n, &b) = r.split("-", n, &b)
def rows(r, &b) = r.lines(&b)
def chomped(r, &b) = r.lines(chomp: true, &b)
s = [+"a-b-c", 1][0]
t = [+"a\nb", 1][0]
p split1(s), split2(s, 2), parts(s, "-"), parts(s)
p(split1(s) { |x| p x })
p(split2(s, 2) { |x| p x })
p rows(t), chomped(t)
p(rows(t) { |x| p x })
p(chomped(t) { |x| p x })
p((split1([s, nil][1]) rescue $!.class), (rows([s, 3][1]) rescue $!.class))

def held(r, b) = r.split("-", &b)
p held(s, nil)
p held(s, proc { |x| p x })

def sub2(r, &b) = r.sub("a", "x", &b)
def gsub2(r, &b) = r.gsub("-", "+", &b)
def gsubh(r, b) = r.gsub("-", "+", &b)
p sub2(s), gsub2(s), gsub2(s) { "?" }
p gsubh(s, nil), (gsubh(s, 3) rescue $!.class)

# the Symbol's proc, whose send hands on the block it is called with
o = { cb: :split, ln: :lines, gs: :gsub }
p o[:cb].to_proc.call("a-b", "-"), o[:cb].to_proc.call("a b"), o[:cb].to_proc.call("a b c", " ", 2)
p o[:ln].to_proc.call("a\nb"), o[:gs].to_proc.call("a-b", "-", "+")
o[:cb].to_proc.call("a-b", "-") { |x| p x }
