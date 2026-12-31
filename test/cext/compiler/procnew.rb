require_relative "procnew"
pr = ProcNew.build(["data"])
GC.start
p pr.call(5), pr.call(5, 6), pr.call
p pr.lambda?, pr.class, pr.arity
p [1, 2].map(&pr)
