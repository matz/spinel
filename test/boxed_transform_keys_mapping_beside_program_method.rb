# transform_keys(mapping) on a boxed receiver, where classes of the program
# define a transform_keys of their own: each value answers its own method,
# and a Hash maps its keys.
class H < Hash
  def transform_keys(hash)
  end
end

class H2 < Hash
  def transform_keys(hash) = super
end

class Box
  def transform_keys(m) = [:box, m]
end

g = [H2.new, :emi][0]
p g.transform_keys({ a: :x })

h2 = H2.new
h2[:a] = 1
xs = [h2, { b: 1 }, Box.new, :emi]
xs[0..2].each { |v| p v.transform_keys({ a: :x, b: :y }) }
begin
  xs[3].transform_keys({ a: :x })
rescue NoMethodError => e
  p e.class
end

# the keyword form: the mapping is the keywords' Hash, built once
ys = [{ a: 1, b: 2 }, Box.new]
ys.each { |v| p v.transform_keys(a: (puts "k"; :x)) }
x = [{ a: 1, b: 2 }, Box.new].first
p x.transform_keys(a: :x)
