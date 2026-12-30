require_relative "ptrnum"
p PtrNum.limits
p PtrNum.number(-1), PtrNum.number(0), PtrNum.positive(1)
lo, hi, above, last = PtrNum.limits
p PtrNum.number(lo), PtrNum.number(hi)
p PtrNum.positive(above), PtrNum.positive(last)
