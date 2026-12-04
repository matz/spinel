# A send's name computed by the run reaches the send through a
# conditional, a sequence, a begin or a write: the name may be any of the
# receiver's methods, not only the names the program spells.
class Calc
  def on_click(a) = "click #{a}"
  def opt(a) = "opt #{a}"
end

ev = "click"
m = ev.empty? ? "on_default" : "on_#{ev}"
puts Calc.new.send(m, 1)
m = if ev.empty? then "on_default" else "on_#{ev}" end
puts Calc.new.public_send(m, 2)
m = case ev when "" then "nothing" else "on_#{ev}" end
puts Calc.new.send(m, 3)

n = "o" + "pt"
m1 = (true ? n : n); puts Calc.new.send(m1, 4)
m2 = begin; n; end; puts Calc.new.send(m2, 5)
m3 = (n if true); puts Calc.new.send(m3, 6)
m4 = (n || "z"); puts Calc.new.send(m4, 7)
m5 = (x = n); puts Calc.new.send(m5, 8)
m6 = (nil; n); puts Calc.new.send(m6, 9)
puts Calc.new.send((nil; n), 10)

def call(o, n) = o.send(n, 11)
puts call(Calc.new, (nil; "o" + "pt"))
p((Calc.new.send((nil; n + "x"), 1) rescue $!.class))
