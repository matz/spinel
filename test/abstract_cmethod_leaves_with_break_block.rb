# An abstract class method whose body only leaves, through whatever form,
# gives its callers the overrides' type.
class Runnable
  def self.filter(options = {}) = self.names
  def self.pick = names
  def self.names = raise(NotImplementedError, "subclass responsibility") { |*| break 9 }
end
class Test < Runnable
  def self.names = ["a:#{self}"]
end
class Spec < Test; end
class Bare < Runnable; end
[Test, Spec].each { |k| p k.filter, k.pick }
begin
  Bare.filter
rescue NotImplementedError => e
  p e.message
end

class Paren
  def self.go = size
  def self.size = (raise "paren")
end
class ParenSub < Paren
  def self.size = 3
end
p ParenSub.go
begin; Paren.go; rescue => e; p e.message; end

class Thrower
  def self.go = label
  def self.label = throw(:done, "thrown")
end
class ThrowerSub < Thrower
  def self.label = :sub
end
p ThrowerSub.go
p catch(:done) { Thrower.go }

class Inst
  def go = value
  def value = raise(NotImplementedError, "inst") { break 1 }
end
class InstSub < Inst
  def value = 1.5
end
p InstSub.new.go
begin; Inst.new.go; rescue NotImplementedError => e; p e.message; end
class Fl
  def self.go = value
  def self.value = fail("f") { break "s" }
end
class FlSub < Fl
  def self.value = { a: 1 }
end
p FlSub.go
