# A superclass named by an alias of BasicObject written under a condition
# or in a loop: the class lacks Object's methods.
Base = BasicObject if ARGV.empty?
class X < Base
end
p Object === X.new
p X.ancestors
begin; X.new.to_s; puts "ok"; rescue NoMethodError; puts "NME"; end
i = 0
while i < 1
  Root = BasicObject
  i += 1
end
class Y < Root
  def hi = :hi
end
p Y.new.hi
begin; Y.new.inspect; puts "ok"; rescue NoMethodError; puts "NME"; end
class P; def to_s = "P!"; end
Par = P if ARGV.empty?
class Z < Par; end
p Z.new.to_s
