# A NilClass method of a builtin's name that hands its argument back in an Array:
# a store into it is one into the caller's object.
class NilClass; def first(a) = [a, 1]; end
def pk(f) = f ? [7] : nil
x = [1, 2]; pk(false).first(x)[0] << "s"; p x
