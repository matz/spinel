class Box
  def sub(*a) = "box"
end
def args(*a) = ARGV.size > 5 ? [] : a
s = [Box.new, +"hello"][1]
p s.sub(*args(/l/, {"l" => "L"}))
