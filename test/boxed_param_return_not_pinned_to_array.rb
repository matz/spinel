# A method that answers its parameter answers whatever each call passes. A
# push of a foreign element onto its value at one call (an Integer onto the
# String Array `split` built) pinned the method's return to the general
# Array, so the String another call passes was converted as an Array and
# raised TypeError. The argument is lifted where its call boxes it instead,
# and a parameter only arrays reach still pins.

def id(to) = to
id("a b".split).push(1)
puts id(+"banner")

x = id("c d".split)
x.push(2)
p x
p id(3)

class Summary
  def summarize(to = [])
    ["l1", "l2"].each { |l| to << l }
    to
  end

  def help = summarize(+"banner\n")
  def to_a = summarize("x y".split)
end

def lines(v) = v.to_a.push(:end)
p lines(Summary.new)
puts Summary.new.help

def pick(f, a, b) = f ? a : b
y = pick(true, "e f".split, [1.5])
y << :k
p y

def wrap(to) = to
w = wrap(ARGV.empty? ? "g h".split : [1])
w << nil
p w

# A typed parameter answered beside a boxed one is lifted where the
# method's value boxes it, and an Array the method builds beside one is
# built as the general Array.
def choose(a, b, f) = f ? a : b
v = choose("x y".split, "a b".split, false)
v << 1
p v
p choose(+"s", "c d".split, false)

def mixed(a, f) = f ? a : [1]
p mixed("text", true)
m = mixed("a b".split, true)
m << 1
p m
k = mixed("text", false)
k << :tag
p k

def first_or(a, b, f)
  return a if f
  b
end
p first_or(+"s", "q r".split, true)
q = first_or(:sym, "u v".split, false)
q << 3
p q
