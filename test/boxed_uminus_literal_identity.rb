# A boxed unary minus reaches the runtime without a typed String call.
# The literal already belongs to the fstring table at the first lookup.
def neg(x) = -x
s = +"abc"
p neg(1)
p neg(s).equal?("abc")
p neg(s).frozen?
s << "d"
p neg(s).equal?("abcd")
