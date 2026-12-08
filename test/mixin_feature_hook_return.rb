# A feature hook that returns before its super, or whose super is under a condition: the module
# is mixed in only where the super runs. The first module has ActiveSupport::Concern's shape.

module Concern
  def self.extended(base)
    base.instance_variable_set(:@count, 0)
  end
  def append_features(base)
    if base.instance_variable_defined?(:@skip)
      puts "skipped #{base}"
      false
    else
      return false if base < self
      @count += 1
      super
      puts "mixed into #{base} (#{@count})"
    end
  end
  def count = @count
end
module Feature
  extend Concern
  def foo = :foo
end
class A; include Feature; end
class B
  @skip = true
  include Feature
end
class C < A
  include Feature
end
class D; include Feature; end
p Feature.count
p A.new.foo, D.new.foo, C.new.foo
p B.include?(Feature), B.new.respond_to?(:foo)

module Picky
  def self.append_features(base)
    if base.name == "PA"
      puts "a"
      return note(base) if base.frozen?
    elsif base.name == "PB"
      return
    else
      unless base.name == "PC"
        puts "other #{base}"
        return false
      end
      puts "c"
    end
    super
    puts "mixed #{base}"
  end
  def self.note(b) = puts("note #{b}")
  def foo = :foo
end
class PA; include Picky; end
class PB; include Picky; end
class PC; include Picky; end
class PD; include Picky; end
p [PA, PB, PC, PD].map { |k| k.include?(Picky) }
p PA.new.foo, PC.new.foo

# a body that only returns: nothing is mixed in
module Never
  def self.append_features(base)
    return false
  end
  def never = :never
end
class PE; include Never; end
p PE.ancestors.include?(Never), (PE.new.never rescue :none)
