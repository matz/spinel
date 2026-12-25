# A send by an element of a table a Hash holds, read by a Range: the names the program spells, not `out_of_reach`.
class R
  def one = 1
  def two = 2
  def out_of_reach = binding.local_variable_set(:q, 1)
end
def in_hash(o, h) = (t = h[:x]; o.send(t[1..3]))
def stored(o, h) = (t = h[:y]; o.send(t[4..6]))
t = { (1..3) => :one, (4..6) => :two }
p in_hash(R.new, { x: t }), stored(R.new, { y: t })
[t, t].each { |x| p R.new.send(x[4..6]) }
