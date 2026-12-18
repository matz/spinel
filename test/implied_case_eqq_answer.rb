# a user === whose answer is no boolean is tested as `if` tests it: 0, a
# String and a Symbol are true, nil is false, with or without a block
# parameter, typed or a container subject
class Ai;  def ===(x) = 0; end
class An;  def ===(x) = nil; end
class As;  def ===(x) = "s"; end
class Ay;  def ===(x) = :y; end
class Aq;  def ===(x) = x == 1 ? 3 : nil; end
class Ab;  def ===(x, &b) = x == 1 ? 7 : nil; end
class Ac
  #: (Array[Integer]) -> Integer
  def ===(x, &b) = 0
end
class Ao
  #: (Ao) -> Integer
  def ===(x, &b) = 0
end
ai, an, as, ay, aq, ab, ac, ao = Ai.new, An.new, As.new, Ay.new, Aq.new, Ab.new, Ac.new, Ao.new
p [(case 1; when ai then :a; else :b; end), (case 1; when an then :a; else :b; end),
   (case 1; when as then :a; else :b; end), (case 1; when ay then :a; else :b; end)]
p [(case 1; when aq then :a; else :b; end), (case 2; when aq then :a; else :b; end),
   (case 1; when ab then :a; else :b; end), (case 2; when ab then :a; else :b; end)]
p [(case [1]; when ac then :a; else :b; end), (case ao; when ao then :a; else :b; end)]
p((case 1; when ai then 10; else 20; end) + (case 2; when aq then 1; else 2; end))
