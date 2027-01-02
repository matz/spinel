# A method every object has, overridden with `...` or a rest that `super`
# hands on: each count reaches it, and a wrong one raises ArgumentError.
def t = (yield rescue "#{$!.class}: #{$!.message}")

class Dots
  def initialize = @a = 5
  def instance_variable_get(...)
    instance_variable_get(1) if ARGV.size > 99
    super
  end
  def instance_variable_set(...) = super
  def instance_variable_defined?(...) = super(...)
  def is_a?(...) = super
  def instance_of?(...) = super(...)
  def respond_to?(...) = super
  def ==(...) = super
  def equal?(...) = super(...)
  def to_s(...) = super
  def dup(...) = super
end

k = Dots.new
p t { k.instance_variable_get }, t { k.instance_variable_get(:@a) }, t { k.instance_variable_get(:@a, 1) }
p t { k.instance_variable_set }, t { k.instance_variable_set(:@a) }, t { k.instance_variable_set(:@a, 7) }
p t { k.instance_variable_set(:@a, 1, 2) }, k.instance_variable_get(:@a)
p t { k.instance_variable_defined? }, t { k.instance_variable_defined?(:@a) }, t { k.instance_variable_defined?(:@b) }
p t { k.is_a? }, t { k.is_a?(Dots) }, t { k.is_a?(Integer) }, t { k.is_a?(Dots, 1) }
p t { k.instance_of? }, t { k.instance_of?(Dots) }
p t { k.respond_to? }, t { k.respond_to?(:foo) }, t { k.respond_to?(:to_s, true) }, t { k.respond_to?(1, 2, 3) }
p t { k.== }, t { k == k }, t { k == 1 }
p t { k.equal? }, t { k.equal?(k) }
p t { k.to_s(1) }, t { k.to_s.class }, t { k.dup(1) }, t { k.dup.class }

class Rest
  def initialize = @a = 5
  def instance_variable_get(*names) = names.empty? ? :none : super
  def instance_variable_set(*) = super
  def kind_of?(*a) = super(*a)
  def eql?(*a, &b) = super(*a, &b)
  def hash(*) = super(*)
  def respond_to?(*a)
    a = [:to_s] if a.empty?
    super
  end
end

r = Rest.new
p t { r.instance_variable_get }, t { r.instance_variable_get(:@a) }, t { r.instance_variable_get(:@a, 1) }
p t { r.instance_variable_set(:@a) }, t { r.instance_variable_set(:@a, 8) }, r.instance_variable_get(:@a)
p t { r.kind_of? }, t { r.kind_of?(Rest) }, t { r.eql? }, t { r.eql?(r) }
p t { r.hash(1) }, t { r.hash.class }, t { r.respond_to? }

# a super that reaches a method of the program takes what it says
class Base
  def is_a?(*a) = [:base, a]
end
class Below < Base
  def is_a?(...) = super
end
p Below.new.is_a?, Below.new.is_a?(1, 2)
