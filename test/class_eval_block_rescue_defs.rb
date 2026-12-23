# A class_eval do-block with a rescue clause of its own, whose body is defs
# alone, defines the methods as a block without the clause does: a def
# raises nothing, so the clause never runs.
String.class_eval do
  def two = 2
rescue NoMethodError
end
p "a".two

v = Symbol.class_eval do
  def tw = 2
rescue => e
  p e
end
p v, :a.tw

class C; end
C.class_eval do
  def a = 1
  def b = 2
rescue StandardError
  p :never
end
p C.new.a + C.new.b

Integer.class_eval do
  begin
    def th = 3
  rescue StandardError
  end
end
p 1.th
