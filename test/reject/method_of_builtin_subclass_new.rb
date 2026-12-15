# A Method of `new` on a class below Array (or Hash, or String) that does not
# define `new`: the builtin's construction has no compiled function to bind.
class MbsList < Array; end
m = MbsList.method(:new)
p m.call(2, 0)
