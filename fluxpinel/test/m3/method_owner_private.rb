# the owner of a builtin method that the table has as a private method, an UnboundMethod that keeps its owner after the class includes a module, and instance_method of an undef'd name

def t
  r = yield
  p r
rescue Exception => e
  puts "#{e.class}: #{e.message}"
end
class K; end
u = K.instance_method(:select)
K.include Enumerable
t { u.owner }
t { K.instance_method(:select).owner }
t { [].method(:initialize_copy).owner }
t { "".method(:initialize_copy).owner }
t { String.instance_method(:initialize_copy).owner }
t { Array.instance_method(:initialize).owner }
t { Array.instance_method(:initialize_copy).owner }
t { Array.instance_method(:initialize).bind(Object.new) }
t { Array.instance_method(:initialize).bind([]).class }
t { String.instance_method(:initialize_copy).bind(1) }
t { Hash.instance_method(:initialize).owner }
t { Object.instance_method(:initialize).owner }
t { Exception.instance_method(:initialize).owner }
t { Integer.instance_method(:initialize_copy).owner }
t { [].method(:initialize).owner }
t { Comparable.instance_method(:puts) }
class K2; undef_method :puts; end
t { K2.instance_method(:puts) }
t { K2.new.method(:puts) }
class K3; def puts(*) = 1; end
t { K3.instance_method(:puts).owner }
t { Array.instance_method(:puts).owner }
t { Array.instance_method(:select).owner }
t { K2.instance_method(:format).owner }
