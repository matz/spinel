# rand, srand, putc and require as the last expression of a block whose
# yield is used answer their value; their statement form has none, and the
# C did not build. putc runs its argument once where its value is used.
def show = p(yield)
def plus = yield + 1
def pair = [yield, 0]
def hold
  x = yield
  x += yield
  p x
end
def give(v) = p(yield(v))
def forward(&b) = show(&b)
def through = show { yield }

srand(1)
show { srand(2) }
show { srand }
srand(3)
show { rand(1) }
show { rand(3..3) }
show { putc("a") }
show { putc(66) }
show { require("set") }
p plus { srand(4) }
p pair { srand(5) }
hold { srand(6) }
forward { srand(7) }
through { srand(8) }
[1, 2].each { |i| show { srand(i) } }
give(1) { |v| rand(v) }
give("x") { |v| putc(v) }
give(2) { |v| next 5 if v == 1; rand(1) }
begin
  give(Float::NAN) { |v| rand(v) }
rescue FloatDomainError => e
  p e.class
end

# a method of the program's of the name keeps its own answer
class Own
  def rand(n) = "own #{n}"
  def go = show { rand(1) }
end
Own.new.go

def once(v)
  print "<"
  v
end
p putc(once(65))
x = putc(once("bc"))
p x
[65, "bc", 66.5].each { |v| p putc(once(v)) }
s = +"xy"
p putc(s).equal?(s)
def last = putc(once(67))
p last
show { putc(once(68)) }
