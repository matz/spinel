# A String subclass value as a `when` value, where a class below it that the
# program makes has a === with a rest parameter: the boxed match cannot call
# that ===, and String#=== would be wrong for an object of that class.
class SS < String; def ==(o) = true; end
class Sub < SS; def ===(*args) = false; end
s = SS.new("q")
u = Sub.new("z")
p(case "q" when s then 1 else 0 end)
p(case "x" when s then 1 else 0 end)
p(case "q" when u then 1 else 0 end)
