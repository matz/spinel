# The block argument runs before the lookup. The reader's arguments
# run only if the lookup succeeds.
class C
  def f(x) = x
  undef f
end
begin
  C.instance_method(:f, &(puts(:before); nil)).bind_call(puts(:too_late))
rescue NameError => err
  p err.name
end
p C.instance_method(:f, &(C.class_eval { def f = :new }; nil)).bind_call(C.new)
