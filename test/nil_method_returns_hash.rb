# A NilClass method of a builtin's name that hands its argument back in a Hash:
# a store into it is one into the caller's object.
class NilClass; def first(a) = {v: a}; end
def pk(f) = f ? [7] : nil
x = %w[p q]; y = pk(false).first(x); y[:v] << :x; p x
