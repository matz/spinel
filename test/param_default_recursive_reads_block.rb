# A parameter default that calls its own method with that argument omitted
# again, and reads the caller's block: it runs in the method's frame, so
# each call's block_given? and yield see the block that call passes.
def m(x, y = (x > 0 ? m(x - 1) { 1 } + (block_given? ? yield : 0) : 0)) = y + 1
p m(2) { 10 }
