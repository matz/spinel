b2 = :upcase.to_proc
p b2.parameters, b2.lambda?, b2.arity
def blk(&b) = b
b3 = blk(&:upcase)
p b3.parameters, b3.lambda?
