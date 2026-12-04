# Class-side self-receiver definers (def self.cm, class << self; def cm,
# define_singleton_method) in inherited class methods target the receiving
# class, while a receiverless `def lex` directly inside the class method
# defines on the lexical class (Base).

class Base
  def self.add_cm
    def self.cm; 123; end
    nil
  end

  def self.add_sc
    class << self
      def sc; :from_sclass; end
    end
    nil
  end

  def self.add_dsm
    define_singleton_method(:dsm) { 99 }
    nil
  end

  def self.add_lex
    def lex; :lexical; end
    nil
  end
end

class Sub < Base; end
class Sub2 < Base; end
class SubSub < Sub; end

p [Base.respond_to?(:cm), Sub.respond_to?(:cm), Sub2.respond_to?(:cm), SubSub.respond_to?(:cm)]
p [Base.singleton_methods(false).sort, Sub.singleton_methods(false).sort, Sub2.singleton_methods(false).sort, SubSub.singleton_methods(false).sort]

Sub.add_cm
Sub.add_sc
Sub2.add_dsm
Sub.add_lex

p [Base.respond_to?(:cm), Sub.respond_to?(:cm), Sub2.respond_to?(:cm), SubSub.respond_to?(:cm)]
p [Sub.cm, SubSub.cm]
p [Base.respond_to?(:sc), Sub.respond_to?(:sc), Sub2.respond_to?(:sc), SubSub.respond_to?(:sc)]
p [Sub.sc, SubSub.sc]
p [Base.respond_to?(:dsm), Sub.respond_to?(:dsm), Sub2.respond_to?(:dsm)]
p Sub2.dsm
p [Base.singleton_methods(false).sort, Sub.singleton_methods(false).sort, Sub2.singleton_methods(false).sort, SubSub.singleton_methods(false).sort]
p [Base.instance_methods(false), Sub.instance_methods(false), Base.new.lex, Sub.new.lex]

# Overriding an existing class method on one subclass, then on Base
class OvCBase
  def self.tag; :base; end
  def self.retag
    def self.tag; :retagged; end
    nil
  end
end
class OvCA < OvCBase; end
class OvCB < OvCBase; end

p [OvCBase.tag, OvCA.tag, OvCB.tag]
OvCA.retag
p [OvCBase.tag, OvCA.tag, OvCB.tag]
OvCBase.retag
p [OvCBase.tag, OvCA.tag, OvCB.tag]

# singleton_method_added hook on a subclass (inherited by SubSub, absent on Base/Sub2)
class HookBase
  def self.add_h
    def self.h; 77; end
  end
end
class HookSub < HookBase
  def self.singleton_method_added(name)
    puts "hook:#{self.name}:#{name}"
  end
end
class HookSub2 < HookBase; end
class HookSubSub < HookSub; end

p HookBase.add_h
p HookSub.add_h
p HookSub2.add_h
p HookSubSub.add_h
p [HookBase.h, HookSub.h, HookSub2.h, HookSubSub.h]

# Namespaced subclass hook
module Ns
  class Base
    def self.add_k
      def self.k; 55; end
      nil
    end
  end
  class Sub < Base
    def self.singleton_method_added(name)
      puts "ns_hook:#{self.name}:#{name}"
    end
  end
end

Ns::Sub.add_k
p Ns::Sub.k
