# A `method` the program gives by define_method or an alias takes the call,
# and an object with a singleton class keeps the earlier NameError.
class K
  define_method(:method) { |n| [:own, n] }
end
p K.new.method(:zz)

class L
  def mine(n) = [:mine, n]
  alias method mine
end
p L.new.method(:yy)

class N
end
o = N.new
def o.uu = 1
begin
  o.method(:zz)
rescue NameError => e
  puts e.name
end
