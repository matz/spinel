# a String pattern that is nil at run time is a TypeError, not a call that changes nothing
def t
  p yield
rescue TypeError => e
  puts e.message
end
def made(x) = x
x = [nil, "b"][0]
y = [nil, "b"][1]
s = +"abcb"
[x, y].each do |k|
  t { s.sub(k, "x") }
  t { s.gsub(k, "x") }
  t { s.dup.sub!(k, "x") }
  t { s.dup.gsub!(k, "x") }
  t { s.sub(k, {"b" => "1"}) }
  t { s.gsub(k, {"b" => 2}) }
  t { s.sub(k, "x", &made(nil)) }
  t { s.gsub(k) { |m| m + "!" } }
  t { "abcb".sub(k, &:upcase) }
end
# on a frozen String gsub! raises FrozenError once its arguments have run; sub! judges the pattern first
def pm(f) = f ? (puts "pattern"; "b") : (puts "pattern"; nil)
def fz
  yield
rescue TypeError, FrozenError => e
  puts "#{e.class}: #{e.message}"
end
f = "abcb".freeze
fz { f.gsub!(pm(false), "x") }
fz { f.gsub!(pm(false), made("x")) }
fz { f.gsub!(pm(false), { "b" => "h" }) }
fz { f.gsub!(pm(true), "x") }
fz { p f.gsub!(pm(false), "x") }
fz { p f.gsub!(pm(false), { "b" => "h" }) }
fz { f.sub!(pm(false), "x") }
w = "abcb".dup
p w.gsub!(pm(true), "x")
p w.gsub!(pm(true), { "x" => "y" })
p w
# the replacement converts ahead of the pattern's TypeError, and a nil receiver comes first
class Rep
  def to_str
    puts "to_str"
    "x"
  end
end
reps = [Rep.new, 5, "x"]
boxed = ["abcb".dup, 1][0]
[0, 1].each do |i|
  r = reps[i]
  fz { boxed.gsub(pm(false), r) }
  fz { boxed.sub(pm(false), r) }
  fz { boxed.gsub!(pm(false), r) }
  fz { "abcb".dup.gsub(pm(false), r) }
  fz { p "abcb".dup.sub!(pm(false), r) }
end
def nr
  yield
rescue NoMethodError => e
  puts e.message
end
gone = [["abcb".dup][5], 1][0]
nr { gone.gsub(pm(false), reps[2]) }
nr { gone.sub(pm(false), reps[1]) }
