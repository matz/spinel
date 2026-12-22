# spinel: gc-stress
class Lim
  def initialize(s)
    @s = s
  end

  def to_str
    @s
  end
end

r = []
"a".upto(Lim.new("e")) { |s| r << s }
p r

r = []
"a".upto(Lim.new("e"), true) { |s| r << s }
p r

p "a".upto(Lim.new("c")).to_a
p "a".upto(Lim.new("c"), true).to_a

r = []
"8".upto(Lim.new("11")) { |s| r << s }
p r

r = []
"b".upto(Lim.new("a")) { |s| r << s }
p r

n = 0
"a".upto(Lim.new("e")) { n += 1 }
p n
