# An Enumerator's include? starts its run after the sought value is
# evaluated, so an argument that grows the source is read through.
s = +"ab"
e = s.each_char
p e.include?((s << "c"; "c"))
t = +"xy"
f = t.each_char
p f.member?((t << "z"; "z"))
p f.find((t << "w"; proc { :none })) { |c| c == "w" }
