# `s[k] op= v`, `s[k] ||= v` and `s[k] &&= v` on a String receiver splice
# the String in place, as `s[k] = v` does, receiver and key read once:
# each was refused ("unsupported index operator assignment").
s = +"ab"
s[0] += "x"
p s
t = s
s[1, 2] += "!"
p s, t
s[0..1] *= 2
p s
s["!"] += "?"
p s
s[0] ||= "z"
p s
begin; s[9] ||= "z"; rescue => e; p e; end
s[0] &&= "Q"
p s
s[/Q+/] += "r"
p s
s[-1] <<= "e"
p s
def k; puts "k"; 1; end
def r; puts "r"; "R"; end
s[k] += r
p s
u = +"abc"
begin; u[5] += "x"; rescue => e; p e.class; end
u[1, 1] &&= "B"
p u
s = +"ab"
x = (s[0] += "x")
p x, s
y = (s[1, 1] ||= "z")
p y
z = (s[0] &&= "Q")
p z, s
class C
  def initialize; @s = +"hello"; end
  def go; @s[0] += "J"; @s[-1, 1] *= 2; @s; end
end
p C.new.go
def mk; puts "mk"; +"abc"; end
mk[1] += "!"
f = "ab"
begin; f[0] += "x"; rescue => e; p e.class; end
