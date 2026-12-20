a1, b1 = true
p b1
a2, b2 = false
p b2
a3, b3 = (1..2)
p b3
a4, b4 = 1.0..2.0
p b4
a5, b5 = ("a".."b")
p b5
a6, b6 = 3r
p b6
a7, b7 = /x/
p b7
a8, b8 = 1i
p b8
a9, b9, c9 = (1...1)
p [a9, b9, c9]

r = (1...1)
b, c = r
p [b, c]

def pair; yield [:x], (1...1); end
pair { |a, (b, c)| p [a, b, c] }
pair { |a, (b, *c)| p [a, b, c] }

def flag; yield 1, true; end
flag { |a, (b, c)| p [a, b, c] }

x, (y, z) = 1, (2..3)
p [x, y, z]

$g1, $g2 = (1..2)
p $g2

class Holder
  @@a, @@b = 1r
  p @@b

  def run
    @a, @b = (1..2)
    p @b
  end
end
Holder.new.run

n, m = 1
m = 2 if ARGV.empty?
p m + 1
