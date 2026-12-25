# the argument of a method that takes a name: a Symbol, a String, or an object with to_str
class Na; attr_accessor :v; def m = 1; end
o = Na.new
K = Class.new
C = { send: -> { o.send(1) }, public_send: -> { o.public_send(1) }, const_get: -> { Na.const_get(1) }, const_set: -> { Na.const_set(1, 2) }, const_defined: -> { Na.const_defined?(1) }, remove_const: -> { Na.send(:remove_const, 1) }, define_method: -> { K.define_method(1) { } }, alias: -> { Na.alias_method(1, :m) }, alias2: -> { Na.alias_method(:q, 1) }, attr: -> { K.attr_accessor(1) }, instance_method: -> { Na.instance_method(1) }, method: -> { o.method(1) }, respond_to: -> { o.respond_to?(1) }, md: -> { Na.method_defined?(1) }, ivar_get: -> { o.instance_variable_get(1) }, ivar_set: -> { o.instance_variable_set(1, 2) }, ivar_def: -> { o.instance_variable_defined?(1) }, cv: -> { Na.class_variable_get(1) }, remove: -> { Na.send(:remove_method, 1) }, undef: -> { Na.send(:undef_method, 1) }, public: -> { Na.send(:public, 1) }, private: -> { Na.send(:private, 1) }, dsm: -> { o.define_singleton_method(1) { } }, struct: -> { Struct.new(1) }, pcm: -> { Na.private_class_method(1) }, private_constant: -> { Na.private_constant(1) }, autoload: -> { Na.autoload(1, "x") }, send_nil: -> { o.send(nil) }, tostr: -> { o.send(Class.new { def to_str = "m" }.new) }, cg_tostr: -> { Na.const_get(Class.new { def to_str = "Na" }.new) } }
C.each do |k, f|
  r = f.call
  puts "#{k}: #{r.inspect.sub(/0x\h+/, "")}"
rescue Exception => e
  puts "#{k}: #{e.class} #{e.message}"
end
# to_str runs once
class Counted; def to_str = (puts("to_str"); "Na"); end
p Object.const_get(Counted.new), Object.const_defined?(Counted.new)
