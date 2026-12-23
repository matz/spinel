# A builtin receiver's tap or then with optional block parameters binds
# them to what Kernel's yields, beside a class of the program that
# defines its own tap; the class's own and a reopened String's are theirs
class P1
  def tap = nil
end
p "a".dup.tap { |s = nil| s << "L" }
p [1, 2].tap { |a, b = 5| p [a, b] }
p 3.then { |x = 0, y = 1| x + y }
p P1.new.tap { |s = 1| p s }
class String
  def then = :mine
end
p "b".then { |s = nil| s }
