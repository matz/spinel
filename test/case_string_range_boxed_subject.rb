# `when "a".."c"` against a subject that holds values of several types covers a
# String in the range, as it does for a subject that is always a String.
def k(x)
  case x
  when "a".."c" then :s
  when "x"..."z" then :t
  else :other
  end
end
[2, "b", nil, "y", "z", :b, "d", 1.5, ["b"]].each { |v| p k(v) }

def sym(x)
  case x
  when :a..:c then :sym
  when "m".."p" then :str
  else :none
  end
end
[:b, "n", :z, 3, "q"].each { |v| p sym(v) }

r = "a".."e"
[r, "c", 9].each do |v|
  case v
  when r then p [:in_r, v]
  else p [:out_r, v]
  end
end

lo = "k"
[3, "l", "z"].each do |v|
  case v
  when lo.."p" then p :dyn_in
  else p :dyn_out
  end
end
