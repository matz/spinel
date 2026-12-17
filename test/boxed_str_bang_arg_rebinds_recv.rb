# A String bang on a boxed receiver changes the String it read and
# leaves the variable as an argument or block rebound it.
class H
  def run
    @s = +"ab"
    p @s.chomp!(@s = +"b")
    p @s
    @s = +"  x  "
    t = @s
    p @s.strip!, t, @s
    p @s.upcase!, t
    p @s.upcase!
    @s = [+"x", 1][0]
  end
end
H.new.run
s = +"abc"
s = [s, 1][0]
u = s
p s.sub!("a") { s = +"zz"; "A" }, s, u
v = [+"hello", 2][0]
p v.gsub!("l", "L"), v
w = [-"fz", 2][0]
begin
  w.upcase!
rescue => e
  p e.class
end
