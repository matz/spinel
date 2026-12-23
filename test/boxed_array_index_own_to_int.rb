# a program's Array#to_int is not applied to an Array index of a boxed String yet (CRuby gives "h" here since it
# answers 0); the index is only not refused
class Array; def to_int = 0; end
s = ["hello", nil][0]
p s[[0]]
p s.slice([0])
