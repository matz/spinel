# A builtin's Method held boxed leaves its match in the method that calls it,
# and that method's caller keeps its own $~
def reads(s) = (s =~ /z/; $~ && $~[0])
reads("zz")
XS = [/\d/.method(:=~), false, "a1".method(:match), "a1b".method(:split)]
def call(x) = x.call("a1")
def dot(x) = x.("a1")
def index(x) = x["a1"]
def eqq(x) = x === "a1"
def first(xs) = xs[0].call("a1")
def pattern(x) = x.call(/\d/)
def block(x) = [1].each { x.call("a1") }
def through(x) = call(x)
def any(x) = ["a1"].any?(x)
def all(x) = ["a1"].all?(x)
def branch(x) = (case "a1" when x then 1 else 2 end)
def pin(x) = (case "a1"; in ^x then 1; else 2; end)
def kept(x)
  x.call("a1")
  $~ && $~[0]
end
def sliced(x)
  ["a1", "a2"].slice_before(x).to_a
  $~ && $~[0]
end
i = ARGV.size
"q9" =~ /q/
call(XS[i])
p $~[0]
dot(XS[i])
p $~[0]
index(XS[i])
p $~[0]
eqq(XS[i])
p $~[0]
first(XS)
p $~[0]
pattern(XS[i + 2])
p $~[0]
pattern(XS[i + 3])
p $~[0]
block(XS[i])
p $~[0]
through(XS[i])
p $~[0]
any(XS[i])
p $~[0]
all(XS[i])
p $~[0]
branch(XS[i])
p $~[0]
pin(XS[i])
p $~[0]
p kept(XS[i]), sliced(XS[i])
p $~[0]
XS[i].call("a1")
p $~[0]

# a method of the program's own with a wrapper's name is no wrapper
def __bam_user(s) = s =~ /\d/
def __bam_split(s) = s.split(/\d/)
"q9" =~ /q/
__bam_user("a1")
p $~[0]
__bam_split("a1b")
p $~[0]

# the limit runs before the String is read
s = +"a1b2"
s.split(/\d/, (s << "c3d"; -1)) { |f| p [f, $~ && $~[0]] }
s = +"a1b2"
s.split(/\d/, (s = +"z"; -1)) { |f| p [f, $~ && $~[0]] }
s = +"a1b2"
s.split(/\d/, (s.replace("x7y8"); 5)) { |f| p [f, $~ && $~[0]] }
