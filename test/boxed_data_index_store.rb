# A Data has no []=: a store of any key into a boxed one is a NoMethodError,
# unless its class defines the method.
D = Data.define(:q) do
  def []=(k, v)
    puts "own #{k.inspect} #{v}"
  end
end
E1 = Data.define(:z)
class Pl; end
def t; yield; rescue NoMethodError => e; p e.message; end
i = 0
L = [D.new(q: 1), E1.new(z: 1), Pl.new, nil]
L.each { |x| t { x[0..1] = "z"; p 0 } }
L.each { |x| t { x[0] = "z"; p 1 } }
L.each { |x| t { x[:q] = "z"; p 2 } }
L.each { |x| t { x["q"] = "z"; p 3 } }
L.each { |x| t { x[L.size + i] = "z"; p 4 } }
L.each { |x| t { x[[1, :a][i]] = "z"; p 5 } }
