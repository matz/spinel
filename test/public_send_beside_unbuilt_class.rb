# A class nothing constructs with a method named public_send: a value of
# more than one type is never one of it, so public_send with a name held in
# a parameter reaches the builtin.
def pub(object, method) = object.public_send(method)
p pub(5, :succ)
p pub("hello", :upcase)

def pub_args(object, method, *args) = object.public_send(method, *args)
p pub_args(5, :+, 3)
p pub_args("abc".match(/b/), :end, 0)
p pub_args("hello", :upcase)

class Unbuilt
  def public_send(a, b = 1, c = 2) = Object.new
end
