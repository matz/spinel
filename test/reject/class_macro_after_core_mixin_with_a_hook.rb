# Module#included is the program's own, and writes the state the macro reads
# when Comparable is mixed in: CRuby defines red_false.
class Module
  def included(base) = base.instance_variable_set(:@on, false)
end
class Color
  @on = true
  include Comparable
  def self.value(name)
    define_method("#{name}_#{@on}") { 1 }
  end
  value :red
end
p Color.instance_methods(false)
