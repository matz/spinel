# A yielding builtin a call site splices is in the C: Enumerable#find's
# `ifnone = nil` holds a boxed nil in the spliced body, and --warn-widen names
# it after emission has decided the splice (the Makefile's infer-test pins
# the warning; a fix that types a nil default moves this pin).
#: (Array[Float] a, Float t) -> Float
def first_above(a, t)
  r = a.find { |x| x > t }
  r.nil? ? -1.0 : r
end
p first_above([1.5, 4.0], 2.0), first_above([1.5], 2.0)
