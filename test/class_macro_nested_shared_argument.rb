# A class-body macro passing its local Array to a macro it calls, whose
# statement left as written changes the parameter in place: the parameter
# is the caller's object, not one a literal in the call's statements could
# make anew, so the form declines and the call runs as written.
module Mac
  def inner(xs)
    xs << :b
    attr_reader :m
  end
  def outer
    items = [:a]
    inner(items)
    @items = items
  end
  def items = @items
end
class C
  extend Mac
  outer
end
p C.items
