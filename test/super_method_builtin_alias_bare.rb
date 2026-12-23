# A Method of an alias of a builtin method, `alias fresh to_s` in a class
# with no to_s of its own: the builtin's Method under the alias's name.
class C
  alias fresh to_s
end
m = C.new.method(:fresh)
p m.super_method
p m.name
p m.original_name
p m.arity
p m.call.start_with?("#<C")
p m.inspect.sub(/0x\h+/, "X")

class D
  alias ins inspect
end
p D.new.method(:ins).super_method
