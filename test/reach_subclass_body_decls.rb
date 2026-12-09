# Verify class-body declarations still work when:
# 1. Sub IS instantiated directly or via Base.make_sub, and private class methods are called via send.
# 2. A subclass overrides def self.attr_reader / def self.private / def self.private_class_method.
# 3. An ancestor extends a module overriding private_class_method.
# 4. An ancestor defines def self.method_added.

$log = []

class Base
  def self.make_sub
    Sub.new(4)
  end

  def initialize(v)
    @v = v
  end

  def work
    @v
  end
end

class Sub < Base
  TAG = 7
  private_constant :TAG
  attr_reader :x

  def initialize(v)
    super
    @x = v * 2
  end

  def work
    secret + @x + TAG
  end
  alias_method :work_alias, :work

  def self.secret_cls
    99
  end
  private_class_method :secret_cls

  private

  def secret
    @v * 5
  end
end

class OverrideSub < Base
  def self.attr_reader(x)
    $log << "override_attr:#{x}"
  end

  def self.private(x)
    $log << "override_priv:#{x}"
  end

  def self.private_class_method(x)
    $log << "override_pcm:#{x}"
  end

  self.attr_reader 11
  self.private 22
  private_class_method 33
end

module DeclHookMod
  def private_class_method(x)
    $log << "mod_pcm:#{x}"
  end
end

class ExtBase
  extend DeclHookMod
end

class ExtSub < ExtBase
  private_class_method 44
end

class HookBase
  def self.method_added(name)
    $log << "added:#{name}"
  end
end

class HookSub < HookBase
  attr_reader :hx
end

puts Base.new(1).work
puts Sub.new(3).work_alias
puts Base.make_sub.work
puts Sub.send(:secret_cls)
puts $log.join("|")
