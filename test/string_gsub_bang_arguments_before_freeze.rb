# gsub! evaluates its arguments, then raises for the freeze, then converts them
def boom = raise(IOError, "r")
def say(v) = (puts "arg #{v.inspect}"; v)
def frz(o, v) = (o.freeze; v)
def run(tag)
  p [tag, (yield)]
rescue => e
  p [tag, e.class]
end
s = "banana".freeze
run(1) { s.gsub!(/a/, boom) }
run(2) { s.gsub!("a", boom) }
run(3) { s.gsub!(say(/a/), say("o")) }
run(4) { s.gsub!(say("a"), say(nil)) }
run(5) { s.gsub!(/a/, say(nil)) }
run(6) { s.gsub!(boom, "o") }
run(7) { s.gsub!(/a/, {"a" => "o"}) }
run(8) { s.gsub!(say("a"), say({"a" => "o"})) }
run(9) { s.gsub!(say(/a/)) { "o" } }
run(10) { x = s.gsub!(/a/, boom); x }
run(11) { x = s.gsub!("a", say("o")); x }
run(12) { s.sub!(/a/, boom) }
run(13) { s.sub!("a", say(nil)) }
t = +"banana"
a = t
run(14) { t.gsub!(/a/, frz(t, "o")) }
u = +"banana"
b = u
run(15) { x = u.gsub!("a", frz(u, "o")); x }
w = +"banana"
c = w
w.freeze
run(16) { w.gsub!(/a/, boom) }
run(17) { x = w.gsub!("a", say("o")); x }
w.gsub!(/a/, boom) rescue p $!.class
w.gsub!("a", say(nil)) rescue p $!.class
p((x = w.gsub!("a", boom) rescue $!.class))
p((w.gsub!(say("a"), say("o")) rescue $!.class))
y = +"banana"
p y.gsub!(say("a"), say("o")), y
p((y.gsub!(/o/, frz(y, nil)) rescue $!.class))
def lit
  p((("banana".freeze).gsub!("a", boom) rescue $!.class))
  "banana".gsub!(say("a"), say("o")) rescue p $!.class
  z = "banana"
  p((z.gsub!("a", boom) rescue $!.class))
  z.gsub!("a", say("o")) rescue p $!.class
end
lit
o = +"banana"
p2 = o
o.freeze
run(18) { o.gsub!(boom) { "x" } }
run(19) { o.gsub!(say(/a/), say({"a" => "o"})) }
run(20) { o.gsub!(boom, {"a" => "o"}) }
run(21) { x = o.gsub!(say("a")) { "x" }; x }
o.gsub!("a", {"a" => say("o")}) rescue p $!.class
o.gsub!(say("a"), "y") rescue p $!.class

# an interpolated pattern runs once
$k = 0
def t = ($k += 1; "a")
def boom = raise(IOError, "r")
s = "banana".freeze
p((s.gsub!(/#{t()}/, say("x")) rescue $!.class), $k)
p((s.gsub!(/#{t()}/, boom) rescue $!.class), $k)
p((s.gsub!(Regexp.new(t()), say("x")) rescue $!.class), $k)
p((s.gsub!(say(/a/), "#{t()}") rescue $!.class), $k)
s.gsub!(/#{t()}/, say(nil)) rescue p $!.class, $k
u = +"banana"
p u.gsub!(/#{t()}/, say("x")), u, $k
u.gsub!(Regexp.new(t()), say("y"))
p u, $k
p u.gsub!(/#{t()}/) { "z" }, $k

# a Hash's values run once, and a chained bang that changed nothing is nil once the arguments have run
v = +"banana"
d = v
p((x = v.gsub!(say("a"), "a" => say("o"))), d)
e = [+"banana"]
f = e[0]
f << ""
p((e[0].gsub!(say("q"), say("z")).gsub!(say("a"), say("o")) rescue $!.message))
p((e[5].gsub!(/#{say("a")}/, "a" => say("o")) rescue $!.message))

# an argument that runs no method of the program's can raise too, ahead of the frozen test
def div(n)
  g = "banana".freeze
  a = %w[a b c]
  m = n > 0 ? ["a"] : nil
  p((g.gsub!("a", "#{4 / n}") rescue $!.class))
  p((g.gsub!(/#{4 % n}/, "x") rescue $!.class))
  p((g.gsub!(a[4 / n], "x") rescue $!.class))
  p((g.gsub!("a", a[4 / n]) rescue $!.class))
  p((g.gsub!("a", 4 / n > 1 ? "x" : "y") rescue $!.class))
  p((g.gsub!("a", "a" => "#{4 / n}") rescue $!.class))
  p((g.gsub!(m[0], "o") rescue $!.class))
  p((g.gsub!("a", NOT_THERE) rescue $!.class))
  p((g.delete_prefix!("#{4 / n}") rescue $!.class))
  g.gsub!("a", "#{4 / n}") rescue p $!.class
  p g
end
div(0)
div(2)

# a possibly-nil shared String slot in statement position raises NoMethodError, not a null dereference
def nil_slot_stmt(mode)
  if mode == :mut
    $gsub_nil_slot = +"banana"
    $gsub_nil_slot << ""
  elsif mode == :frz
    $gsub_nil_slot = (+"banana").freeze
  end
  s = $gsub_nil_slot
  a = s
  a << "" if mode == :mut
  begin
    s.gsub!("a", "b")
    p [:lit, mode, a]
  rescue => e
    p [:lit, mode, e.class, e.message]
  end
  begin
    s.gsub!(say("b"), say("c"))
    p [:side, mode, a]
  rescue => e
    p [:side, mode, e.class, e.message]
  end
end
nil_slot_stmt(:nil)
nil_slot_stmt(:frz)
nil_slot_stmt(:mut)

