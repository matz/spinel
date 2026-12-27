# A Method of an object called with an object: its thunk unboxes the
# argument through the class check, which the program needs then even
# when nothing else asks a class.
class Truth
end
value = Truth.new
p value.method(:!=).call(value)
p value.method(:==).call(value)
p value.method(:equal?).call(Truth.new)
