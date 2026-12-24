class Tape
  def initialize(s) = @s = s
  def each_char
    return to_enum(:each_char) unless block_given?
    @s.each_char { |c| yield c.upcase }
  end
end
t = Tape.new("abc")
r = t.each_char.with_index { |c, i| break i if c == "B" }
p r
s = "xyz"
r2 = s.each_char.with_index { |c, i| break i if c == "y" }
p r2
p "hey".each_char.with_index { |c, i| }
