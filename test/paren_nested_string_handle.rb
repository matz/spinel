# Multi-statement parenthesized sequence spilling a native String handle tail.
def paren_spill_handle(i)
  s = +"x"
  p((nil; [s, s][i] || "fallback"))
  p((nil; (nil; [s, s][i] || "fallback")))
  r1 = (nil; [s, s][i] || "fallback")
  r2 = (nil; (nil; [s, s][i] || "fallback"))
  [r1, r2, r1.equal?(s), r2.equal?(s)]
end

p paren_spill_handle(0)
