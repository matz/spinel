def before_reopening(s)
  s.upcase!
  s.tr!("A", "B")
  p s
end

before_reopening(+"ab")

class String
  def upcase!
    puts "upcase override"
    self
  end

  def tr!(from, to)
    puts "tr override"
    self
  end
end

s = +"ab"
s.upcase!
s.tr!("A", "B")
p s
