# delete_prefix! and delete_suffix! given an argument that is typed only at run
# time: the String is used, and another class raises TypeError
x = [1, "_"][1]
s = +"_a_"
s.delete_prefix!(x)
s.delete_suffix!(x)
p s

def strip(str, sep)
  str.delete_prefix!(sep)
  str.delete_suffix!(sep)
  str
end
p strip(+"--b--", "--")
p strip(+"c", [nil, "c"][1])

t = +"xyx"
p t.delete_prefix!(x), t
p t.delete_prefix!([2, "x"][1]), t
p t.delete_suffix!([2, "x"][1]), t
p t.delete_suffix!([2, "q"][1]), t

class Box
  attr_accessor :v
end
b = Box.new
b.v = +"__k__"
b.v.delete_prefix!(x)
b.v.delete_suffix!(x)
p b.v

[1, nil, :_, [1]].each do |bad|
  u = +"_a_"
  begin
    u.delete_prefix!(bad)
  rescue TypeError => e
    puts e.message
  end
  begin
    u.delete_suffix!(bad)
  rescue TypeError => e
    puts e.message
  end
  p u
end

f = "_a_"
begin
  f.delete_prefix!(x)
rescue FrozenError => e
  puts e.class
end
