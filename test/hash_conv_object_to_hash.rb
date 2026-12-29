# Kernel#Hash of a value whose #to_hash is a reopened Object's: an object of
# the program, and a builtin value, each of a known class and held beside
# other values.
class Object
  def to_hash = { of: self.class.name }
end

class Plain
  def to_s = "plain"
end

class Own
  def to_hash = { own: 1 }
end

class Sub < Plain; end

def t(label)
  puts "#{label}: #{yield.inspect}"
rescue TypeError, ArgumentError => e
  puts "#{label}: #{e.class}: #{e.message}"
end

pl = Plain.new
t(:plain) { Hash(pl) }
t(:sub) { Hash(Sub.new) }
t(:own) { Hash(Own.new) }
t(:string) { Hash("s") }
t(:integer) { Hash(3) }
t(:float) { Hash(1.5) }
t(:symbol) { Hash(:s) }
t(:range) { Hash(1..2) }
t(:array) { Hash([1]) }
t(:empty) { Hash([]) }
t(:literal) { Hash({}) }
t(:nil) { Hash(nil) }
t(:hash) { Hash({ a: 1 }) }
t(:object) { Hash(Object.new) }
[pl, Sub.new, Own.new, "s", 3, 1.5, :s, 1..2, [1], [], {}, nil, { a: 1 }, true, Object.new].each do |v|
  t(:mixed) { Hash(v) }
end
h = Hash(pl)
h[:more] = 2
p h, h.size
