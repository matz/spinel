# A `when` value that changes the String subject before String#=== runs:
# the match must not use the subject's old bytes.
class SS < String
  def ==(o) = false
end
s = +"a"
m = SS.new("a")
p(case s; when (s.replace("b" * 1024); m) then 1; else 0; end)
def grow(x, v)
  x << "y" * 600
  v
end
u = +"q"
p(case u; when grow(u, SS.new("q")) then 1; else 0; end)
w = +"k"
n = SS.new("k")
p(case w; when n then 1; else 0; end)
# An earlier value of the same `when`, or an earlier arm, changes the subject.
s = +"a"
p(case s; when (s << "x"; 1), m then 1; else 0; end)
s = +"a"
p(case s; when (s.replace("b" * 1024); 2) then 2; when m then 1; else 0; end)
def own_eq_in_method(m, w)
  case w
  when (w.replace("q"); nil) then 9
  when m then 1
  else 0
  end
end
p own_eq_in_method(SS.new("r"), +"r")
$g = +"g"
G = SS.new("g")
p(case $g; when ($g.replace("h"); 3) then 3; when G then 1; else 0; end)
class C
  def initialize; @s = +"i"; end
  def mut; @s.replace("j"); 7; end
  def go(m) = (case @s; when mut then 7; when m then 1; else 0; end)
end
p C.new.go(SS.new("i"))
v = +"k"
mm = SS.new("k")
p(case v; when (case v; when "zz" then 1; end; v.replace("l"); 8) then 8; when mm then 1; else 0; end)
# A String literal subject: no code can change it.
def lit_subject(m) = (case "lit"; when m then 1; else 0; end)
p lit_subject(SS.new("lit"))
