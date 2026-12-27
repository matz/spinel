# pow with a splat beside the exponent may run with the exponent alone, so
# (-4).pow(0.5, *tail(true)) counts as making a Complex: Math.sqrt of a boxed
# value of unknown class stays boxed. (The pow itself is not run: Spinel
# raises Math::DomainError on it.)
def tail(empty) = empty ? [] : [7]
p((-4).pow(0.5, *tail(true))) if ARGV.size > 5
v = Marshal.load(Marshal.dump(16))
puts Math.sqrt(v) if v.is_a?(Numeric)
