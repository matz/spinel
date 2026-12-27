# Method#owner of a class's own inspect ahead of a later def of the name,
# shown by the program's inspect.

class A; end
class B < A; end

held = B.method(:inspect)
maybe = (B.method(:inspect) rescue nil)
p held.owner.equal?(Module)
class Class; def inspect = "a class"; end
p held.owner, maybe.owner, held.owner.equal?(Module)
p held.call.class
