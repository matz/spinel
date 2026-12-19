# A block that answers a value through `next` or ends in a read of a constant
# that raises (a private one read through its scope, one defined nowhere):
# the read raises NameError, and the `next` arm's value comes through.
class P
  A = 1
  private_constant :A
end
def try
  p yield
rescue NameError => e
  p e.class
end
try { next [1] if ARGV.size == 99; P::A }
try { next [1] if ARGV.size != 99; P::A }
try { next 5 if ARGV.size == 99; Nope }
try { next "s" if ARGV.size == 99; (P::A) }
begin
  p [1, 2].map { |x| next [x] if x == 1; P::A }
rescue NameError => e
  p e.class
end
try { 1 }
try { next [1] if ARGV.size != 99; P::A }
try { next({ a: 1 }) if ARGV.size == 99; P::A }
