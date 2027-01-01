# A literal or a pin in a case/in meets a subject of any builtin kind.
class Plain; end
def loud = (puts "loud"; "s")

# each subject has a static type of its own
def show(*matched) = puts(matched.map { |m| m ? 1 : 0 }.join)
one = 1
time = Time.at(0)
show((time in 1), (time in "x"), (time in :a), (time in 1.5), (time in ^one), (time in ^time), (time in 1 | nil))
re = /a/
show((re in 1), (re in "a"), (re in ^re))
pr = proc { 1 }
show((pr in 1), (pr in "a"), (pr in nil))
klass = Plain
show((klass in 1), (klass in "Plain"), (klass in :Plain), (klass in Class))
show((Kernel in 1), (Kernel in Module))
md = "a".match(/a/)
show((md in 1), (md in "a"), (md in MatchData))
err = RuntimeError.new("a")
show((err in 1), (err in "a"), (err in RuntimeError))
enum = [1].each
show((enum in 1), (enum in "a"), (enum in Enumerator))
comp = Complex(1, 0)
show((comp in 1), (comp in 1.0), (comp in "a"), (comp in 2))
rat = Rational(1, 2)
show((rat in 0.5), (rat in 1), (rat in :a))

r = case time
    in 1 then :int
    in "x" then :str
    in Time then :time
    end
p r

# a pin of another kind than the subject, or whose kind only the run time knows
yes = true
show((one in ^yes), (yes in ^one), (one in ^klass), (klass in ^one), (klass in ^klass))
["5", 5, :b, 5.0, true, nil].each do |v|
  int = 5
  flt = 5.0
  sym = :b
  show((int in ^v), (flt in ^v), (sym in ^v), (yes in ^v), (time in ^v))
end

# `when`, with a Rational and a Complex subject
[Rational(1, 2), Rational(3)].each do |q|
  p(case q
    when "x", :a, nil, true then 1
    when loud then 2
    when 3 then 3
    when 0.5 then 4
    end)
end
p(case comp when "x" then 1 when nil then 2 when 1 then 3 end)
