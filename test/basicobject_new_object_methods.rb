# Bare BasicObject.new instances lack Object/Kernel methods both directly
# and when held in boxed (poly) slots, while retaining BasicObject's own.

b = BasicObject.new

def catch_nm
  yield
rescue NoMethodError => e
  [:no_method, e.name]
end

p [:own_eq, b == b, b != b, !b, b.equal?(b), b.__id__.is_a?(Integer)]
p [:own_ie, b.instance_eval { self.equal?(b) }, b.instance_exec(40) { |x| x + 2 }]
p [:own_send, b.__send__(:==, b)]

p [:direct_to_s, catch_nm { b.to_s }]
p [:direct_inspect, catch_nm { b.inspect }]
p [:direct_nil?, catch_nm { b.nil? }]
p [:direct_class, catch_nm { b.class }]
p [:direct_is_a?, catch_nm { b.is_a?(Object) }]
p [:direct_respond_to?, catch_nm { b.respond_to?(:to_s) }]
p [:direct_dup, catch_nm { b.dup }]
p [:direct_freeze, catch_nm { b.freeze }]
p [:direct_object_id, catch_nm { b.object_id }]
p [:direct_hash, catch_nm { b.hash }]
p [:direct_tap, catch_nm { b.tap { |x| x } }]
p [:direct_itself, catch_nm { b.itself }]

# Boxed array mixing BasicObject.new, a String, and nil
items = [BasicObject.new, "hi", nil]
p [:boxed_to_s, items.map { |x| catch_nm { x.to_s } }]
p [:boxed_inspect, items.map { |x| catch_nm { x.inspect } }]
p [:boxed_nil?, items.map { |x| catch_nm { x.nil? } }]
p [:boxed_class, items.map { |x| catch_nm { x.class } }]
p [:boxed_is_a?, items.map { |x| catch_nm { x.is_a?(String) } }]
p [:boxed_respond_to?, items.map { |x| catch_nm { x.respond_to?(:to_s) } }]
p [:boxed_dup, items.map { |x| catch_nm { x.dup } }]
p [:boxed_freeze, items.map { |x| catch_nm { x.freeze } }]
p [:boxed_safe_nav, items.map { |x| catch_nm { x&.to_s } }]

# defined? on BasicObject.new vs String
p [:def_direct, defined?(b.to_s), defined?(b.inspect), defined?(b.nil?), defined?(b.class)]
p [:def_own, defined?(b == b), defined?(b.__id__), defined?(b.__send__), defined?(b.instance_eval)]
p [:def_boxed_to_s, items.map { |x| defined?(x.to_s) }]
p [:def_boxed_id, items.map { |x| defined?(x.__id__) }]

# Side-effect order: arguments evaluate before NoMethodError is raised
log = []
p [:side_effect, catch_nm { b.is_a?((log << :arg; Object)) }, log]
