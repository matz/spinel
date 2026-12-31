# Range#cover?(Range) / Range#cover?(FloatRange) must evaluate receiver before
# the argument, matching Ruby's left-to-right call evaluation order.
log = []

def mk_int(log, tag, lo, hi)
  log << tag
  lo..hi
end

def mk_flt(log, tag, lo, hi)
  log << tag
  lo..hi
end

p mk_int(log, :r1, 1, 10).cover?(mk_int(log, :a1, 2, 5))
p log
log.clear

p mk_int(log, :r2, 1, 10).cover?(mk_flt(log, :a2, 2.5, 5.5))
p log
log.clear

p mk_int(log, :r3, 1, 10).cover?(mk_int(log, :a3, 2, 12))
p log
