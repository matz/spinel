# spinel: reject-define-method-name
# A send of a computed name with two arguments may be a definer's
# (define_singleton_method(:raise, ...), const_set(:NotImplementedError,
# ...)) that changes what the guard runs: the residual's String is not
# checked that way, and the macro's define_method is refused as before.
class Box
  def put(k, v) = (@h ||= {})[k] = v
end
class Registry
  def self.bang(c) = (c << "!")
end
module Macros
  def belongs_to(name)
    fk = "#{name}_id"
    Registry.bang(fk)
    define_method(fk) { 1 }
  end
end
m = ARGV.first || "put"
Box.new.send(m, :a, 1)
class Comment
  extend Macros
  belongs_to :todo
end
p Comment.instance_methods(false).sort
