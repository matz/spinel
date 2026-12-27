# A NilClass method that hands its argument back: a store into the answer is
# one into the caller's object.
class NilClass; def zq(a) = a; end
x = [1, 2]; y = nil.zq(x); y << "s"; p x
