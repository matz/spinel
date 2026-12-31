# The class of the keywords that `**h` of a Hash subclass gives.
class Sub < Hash; end
def try(name)
  p [name, yield]
end
def keys(**k) = k.class
def after(a = 0, **k) = [a, k.class]
def rest(*a) = a.map(&:class)
def forward(...) = keys(...)
ruby2_keywords def kept(*a) = a.map(&:class)
ruby2_keywords def passed(*a) = rest(*a)
ruby2_keywords def named(*a) = keys(*a)
ruby2_keywords def flagged(*a) = [Hash.ruby2_keywords_hash?(a[-1]), a[-1].equal?($full), a[-1]]
full = $full = Sub.new.merge!({ x: 1 })
none = Sub.new

# a ruby2_keywords method keeps the class
try(:kept) { kept(**full) }
try(:kept_two) { kept(1, **full) }
try(:kept_more) { kept(**full, y: 2) }
try(:kept_plain) { kept(x: 1) }
try(:passed) { passed(**full) }
try(:named) { named(**full) }
try(:flagged) { flagged(**full) }
try(:kept_method) { method(:kept).call(**full) }
try(:kept_send) { send(:passed, **full) }
p full, Hash.ruby2_keywords_hash?(full)

# an empty one goes to a def as it is, and is a new Hash past a builtin method
try(:def) { keys(**none) }
try(:send) { send(:keys, **none) }
try(:forward) { forward(**none) }
try(:proc) { proc { |**k| k.class }.call(**none) }
try(:lambda) { ->(**k) { k.class }.(**none) }
try(:method) { method(:keys).call(**none) }
try(:method_arg) { method(:after).call(1, **none) }
try(:method_forward) { method(:forward).call(**none) }
try(:method_proc) { method(:keys).to_proc.call(**none) }
try(:bind_call) { method(:keys).unbind.bind_call(self, **none) }
try(:compose) { (method(:keys) >> :itself.to_proc).call(**none) }
try(:curry) { method(:keys).curry.call(**none) }
try(:curry_lambda) { ->(**k) { k.class }.curry.call(**none) }
try(:instance_exec) { instance_exec(**none) { |**k| k.class } }
try(:class_exec) { Sub.class_exec(**none) { |**k| k.class } }
try(:fiber) { Fiber.new { |**k| k.class }.resume(**none) }

# one with entries keeps the class past them too
try(:full_method) { method(:keys).call(**full) }
try(:full_instance_exec) { instance_exec(**full) { |**k| k.class } }

class Made
  attr_reader :k
  def initialize(**k) = @k = k.class
  define_method(:defined) { |**k| k.class }
  def method_missing(name, **k) = [name, k.class]
  def respond_to_missing?(*) = true
end
try(:new) { Made.new(**none).k }
try(:new_method) { Made.method(:new).call(**none).k }
try(:defined) { Made.new.defined(**none) }
try(:defined_method) { Made.new.method(:defined).call(**none) }
try(:missing) { Made.new.other(**none) }
try(:missing_method) { Made.new.method(:other).call(**none) }

# a bare super of a ruby2_keywords method
class Base
  def go(*a, **k) = [a, k.class]
end
class Under < Base
  ruby2_keywords def go(*a) = super
end
try(:super) { Under.new.go(1, **full) }
try(:super_empty) { Under.new.go(1, **none) }
