# defined?(yield) answers as block_given? does, also where the block
# comes as a Proc value (`&pr`) or through a method version's entry

def g
  defined?(yield)
end
p g { 42 }
p g { def g = 1 if ARGV.size > 99; 42 }
p g

def gb(&blk)
  defined?(yield)
end
p gb { 1 }
p gb { def gb = 1 if ARGV.size > 99; 1 }
p gb

def d
  defined?(yield)
end
def fwd(&b) = d(&b)
pr = ARGV.empty? ? proc { 1 } : nil
p d(&pr)
p d(&nil)
p fwd { 2 }
p fwd
