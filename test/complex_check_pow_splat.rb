# pow given a splat may run with a fractional exponent alone: (-4).pow(0.5)
# makes a Complex, which then reaches Math.sqrt.
def tail(empty)
  empty ? [] : [7]
end

args = [0.5, *tail(true)]
vals = [(-4).pow(*args), 9]
vals.each { |v| p Math.sqrt(v) }
p 3.pow(*[4, *tail(false)])
