@fs = [1.5]
def fs = (@fs.frozen? ? [] : @fs)
fs << 2
p @fs
def gs = @fs.dup
gs << "q"
p @fs
