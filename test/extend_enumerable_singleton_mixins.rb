# Enumerable class-method discovery respects lexical scope on explicit
# singleton mixins, singleton prepend precedence over later includes, and
# hooks defined in top-level `class << M` blocks.

module CustomMap
  def map(*)
    :custom
  end
end

class LexScopeK
  module CustomMap; end
  extend Enumerable
  def self.each
    yield 1
  end
end
LexScopeK.singleton_class.prepend(CustomMap)
p LexScopeK.map { |x| x }

class PrepThenInc
  def self.each
    yield 1
  end
end
PrepThenInc.singleton_class.prepend(Enumerable)
PrepThenInc.singleton_class.include(CustomMap)
p PrepThenInc.map { |x| x + 1 }

class IncThenPrep
  def self.each
    yield 1
  end
end
IncThenPrep.singleton_class.include(CustomMap)
IncThenPrep.singleton_class.prepend(Enumerable)
p IncThenPrep.map { |x| x + 1 }

class PrepThenPrepCustom
  def self.each
    yield 1
  end
end
PrepThenPrepCustom.singleton_class.prepend(Enumerable)
PrepThenPrepCustom.singleton_class.prepend(CustomMap)
p PrepThenPrepCustom.map { |x| x + 1 }

class PrepCustomThenPrepEnum
  def self.each
    yield 1
  end
end
PrepCustomThenPrepEnum.singleton_class.prepend(CustomMap)
PrepCustomThenPrepEnum.singleton_class.prepend(Enumerable)
p PrepCustomThenPrepEnum.map { |x| x + 1 }

module HookMod; end
class << HookMod
  def included(base)
    base.extend(Enumerable)
  end
end
class HookTarget
  include HookMod
  def self.each
    yield 1
    yield 2
  end
end
p HookTarget.map { |x| x + 1 }
