# include and prepend call the append_features and prepend_features of the
# module, then its hook; a super from one of the program's reaches the
# builtin one.

module Con
  def self.extended(base) = base.instance_variable_set(:@deps, [])

  def append_features(base)
    if base.instance_variable_defined?(:@deps)
      base.instance_variable_get(:@deps) << self
      false
    else
      return false if base < self
      @deps.each { |dep| base.include(dep) }
      super
      base.extend const_get(:ClassMethods) if const_defined?(:ClassMethods)
      base.class_eval(&@blk) if instance_variable_defined?(:@blk)
    end
  end

  def included(base = nil, &block)
    if base.nil? then @blk = block else super end
  end
end

module Dep
  extend Con
  included { def from_dep = :dep }
end

module B
  extend Con
  include Dep
  included do
    def plain = :plain
    define_method(:dm) { :dm }
  end
  module ClassMethods
    def cm = :cm
  end
  def inst = :inst
end

class T; include B; end
p T.instance_methods(false).sort, T.ancestors.first(3), T.cm, T.new.inst, T.new.from_dep
p B.ancestors, T.include?(Dep)
class T; include B; end
p T.ancestors.first(3)

# no super: the module does not go in, and the hook still runs
module Skip
  def self.append_features(base) = puts("append #{base}")
  def self.included(base) = puts("included #{base}")
  def skipped = 1
end
class S; include Skip; end
p S.ancestors.include?(Skip), S.new.respond_to?(:skipped)

# the order of two modules of one include
module O1; def self.append_features(b) = (puts "O1"; super); end
module O2; def self.append_features(b) = (puts "O2"; super); end
class O; include O1, O2; end
p O.ancestors.first(3)

# prepend_features
module Pre
  def self.prepend_features(base)
    puts "prepend #{base}"
    super
  end
  def self.prepended(base) = puts("prepended #{base}")
  def hi = "pre " + super
end
class P
  def hi = "p"
  prepend Pre
end
p P.new.hi, P.ancestors.first(2)

# a send of the builtin method
module Direct; def d = :d; end
class D; end
Direct.send(:append_features, D)
p D.new.d, D.include?(Direct)

# a call with a receiver raises: append_features and prepend_features are
# private; send and a super of the program's method reach them
module Plain; end
k = Class.new
p((Plain.append_features(k) rescue [$!.class, $!.message]), k.include?(Plain))
p((Plain.prepend_features(k) rescue [$!.class, $!.message]), k.ancestors.include?(Plain))
p((Plain.public_send(:append_features, k) rescue [$!.class, $!.message]), k.include?(Plain))
p((Plain.public_send(:prepend_features, k) rescue [$!.class, $!.message]), k.ancestors.include?(Plain))
Plain.send(:append_features, k)
p k.include?(Plain)
p((Plain.send(:append_features, 5) rescue [$!.class, $!.message]))
p((Plain.send(:prepend_features, "s") rescue [$!.class, $!.message]))
