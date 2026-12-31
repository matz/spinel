# A respond_to_missing? of another class answers only for that class's objects:
# a Class subject or an object of an unrelated class has no to_str, so
# String#=== gives false and never asks the pattern's ==.
class Bar; end
class Foo
  def respond_to_missing?(n, p = false) = true
end
class SS < String
  def ==(o) = true
end
t = SS.new("q")
p(case Foo when t then 1 else 0 end)
p(case Bar.new when t then 1 else 0 end)
p Foo.new.respond_to?(:x)
