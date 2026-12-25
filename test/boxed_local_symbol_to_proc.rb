# `x.to_proc` of a local written from a Hash entry that holds a Symbol: the
# Symbol's lambda, or the value's own to_proc where it is another kind.
class R
  def yes? = true
end

options = [{ allow_nil: :yes? }]
opt = options[0][:allow_nil]
p opt.to_proc.call(R.new)

mixed = [{ a: :succ }, { a: proc { 7 } }]
mixed.each do |o|
  v = o[:a]
  p v.to_proc.call(1)
end

def call_it(h)
  x = h[:k]
  pr = x.to_proc
  x = 2
  p pr.call("ab"), pr.arity, pr.lambda?, x
end
call_it({ k: :upcase })

h = [{ z: nil }, { z: :x }]
z = h[0][:z]
begin
  z.to_proc
rescue NoMethodError => e
  p e.message
end
