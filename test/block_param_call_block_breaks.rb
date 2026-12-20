# A call of a method's own &block parameter with a block of its own that
# may break, the method inlined at its one call site.
def bpcb_invoke(&callback)
  callback.call(1) { break 0 if ARGV.size > 99; "inner" }
end
bpcb_invoke { |v, &block| p [v, block.call] }
def bpcb_value(&callback)
  x = callback.call(2) { |n| break n * 10 if n > 2; "low" }
  p x
end
bpcb_value { |v, &block| [v, block.call(v), block.call(v + 1)] }
