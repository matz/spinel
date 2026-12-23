# any?, all?, none? and one? of a typed Array ask `pattern === element`. A
# Regexp or a Range that is no literal at the call was answered as a value
# no element is == to, so any? was always false and none? always true.
# count(v) asks ==, and still finds none.

def words(a, re) = [a.any?(re), a.all?(re), a.none?(re), a.one?(re), a.count(re)]
p words(["# foo", "bar"], /fo+/)
p words(["# foo", "bar"], /zz/)
p words(["a", "ab"], /a/)
p words([], /a/)

RE = /b/
p [["a", "b"].any?(RE), ["a", "b"].all?(RE), ["a", "b"].none?(RE), ["a", "b"].one?(RE)]
built = Regexp.new("x" + "+")
p [["axx", "b"].any?(built), ["axx", "b"].one?(built), ["b"].none?(built)]

class Lexer
  def initialize(re) = @re = re
  def comment?(lines) = lines.any?(@re)
  def clean?(lines) = lines.none?(@re)
end
l = Lexer.new(/\A#/)
p l.comment?(["x = 1", "# note"]), l.clean?(["x = 1", "# note"]), l.clean?(["x = 1"])

def ints(a, r) = [a.any?(r), a.all?(r), a.none?(r), a.one?(r), a.count(r)]
p ints([1, 5, 9], 4..6)
p ints([1, 5, 9], 0..10)
def ints_f(a, r) = [a.any?(r), a.all?(r), a.none?(r), a.one?(r)]
p ints_f([1, 5, 9], 4.5..5.5)
def floats(a, r) = [a.any?(r), a.all?(r), a.none?(r), a.one?(r)]
p floats([1.0, 2.5], 2..3)
def floats_f(a, r) = [a.any?(r), a.all?(r), a.none?(r), a.one?(r)]
p floats_f([1.0, 2.5], 0.5..3.0)
def strs(a, r) = [a.any?(r), a.all?(r), a.none?(r), a.one?(r)]
p strs(["b", "z"], "a".."c")
def ints_re(a, r) = [a.any?(r), a.all?(r), a.none?(r), a.one?(r)]
p ints_re([1, 2], /1/)

# a Proc's === calls it
def pick(a, q) = [a.any?(q), a.all?(q), a.none?(q), a.one?(q)]
p pick(["a", "bb"], ->(x) { (x + "!").size > 2 })

# the match any? stops at is $~'s
def last_match(a, re)
  a.any?(re)
  $~ && $~[0]
end
p last_match(["zfoo", "b1", "b2"], /b\d/)
