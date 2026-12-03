# `a.minmax` on a Float Array is answered by the native walk: Enumerable#minmax's
# own Ruby body is in no function and spliced by no call site, so --warn-widen
# names none of its slots (the Makefile's infer-test compiles this with --warn-widen).
#: (Array[Float] a) -> Float
def spread(a)
  lo, hi = a.minmax
  hi - lo
end
p spread([1.5, 4.0, 2.5])
