# A top-level def named like a Kernel output or process function, which
# takes a block parameter, answers its own value, with or without a block
def printf(t, &b) = t.transform_keys(&b)
p printf({1 => 2}).class
p printf({1 => 2}) { _1 + 1 }

def inner(&blk) = (blk ? blk.call : 0)
def abort(&blk) = inner(&blk)
puts abort { 7 }
puts abort

def warn(x, &b) = b ? b.call(x) : [x]
p warn(3)
p warn(3) { _1 * 2 }

def putc(x, &b) = (b ? b.call(x) : x.to_s * 2)
p putc(4)
p putc(4) { _1 + 1 }
