class Pattern
  def ==(o) = true
end
class Sub < Pattern
  def ===(o, extra = 0) = false
end
#: (bool) -> Pattern
def make(plain) = plain ? Pattern.new : Sub.new
[true, false].each do |f|
  b = make(f)
  r = (case 1 when b then :y else :n end)
  puts "val #{r}"
  case 1
  when b then puts "stmt y"
  else puts "stmt n"
  end
end
