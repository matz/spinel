# A statement whose value is thrown away fills no slot, so its nil does not
# take a small immutable class off its by-value struct: a begin whose rescue
# arm prints, a rescue modifier, a conditional with a nil arm, a loop body's last
# statement. A value that is used still answers its nil.
class D
  attr_reader :a, :b
  def initialize(a, b); @a = a; @b = b; end
end

# E's nils are used: it keeps its pointer
class E
  attr_reader :a, :b
  def initialize(a, b); @a = a; @b = b; end
end

# F's thrown-away nils are in parentheses, which the emitter renders as an
# expression: it keeps its pointer, and the statements still compile
class F
  attr_reader :a
  def initialize(a); @a = a; end
end

def mk(n) = D.new(n, n + 1)
def mkf(n) = F.new(n)
def badf = F.new(1, 2)
def mke(n) = E.new(n, n + 1)
def bade = E.new(1, 2, 3)
def bad = D.new(1, 2, 3)
def none = nil

begin
  bad
rescue ArgumentError => e
  puts e.message
end
p mk(1).a

begin
  bad
rescue ArgumentError
  nil
end
p mk(2).b

bad rescue nil
p mk(3).a

c = rand(2) > 5
c ? mk(3) : none
if c then mk(4) else puts "e" end
c && mk(5)
i = 0
while i < 2
  i += 1
  c ? mk(i) : nil
end
p mk(7).a

r = begin
  bade
rescue ArgumentError
  puts "x"
end
p r.nil?

r2 = [1, 9].map { |k| k > 5 ? mke(k) : none }
p r2[0].nil?, r2[1].a

def ml(c) = c ? mke(8) : none
p ml(false).nil?, ml(true).a

(begin
  badf
rescue ArgumentError
  nil
end)
(mkf(2) rescue nil)
(c ? mkf(3) : nil)
p mkf(4).a
