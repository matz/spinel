class String
  def upcase
    "plain"
  end

  def reverse
    "other"
  end

  def gsub!(pattern, replacement)
    p [pattern, replacement]
    "override"
  end
end

s = +"ab"
p s.upcase, s.reverse
p s.upcase!.equal?(s), s
s.reverse!
p s
s.gsub!("B", "x")
p s

v = [+"cd", 1][0]
p v.upcase!.equal?(v), v
p v.reverse!.equal?(v), v
p v.gsub!("D", "y"), v
