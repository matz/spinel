# concat asks its argument for to_ary, a method of the program's that writes
# the state the macro reads next: CRuby defines a_false.
class Names
  def initialize(owner) = @owner = owner
  def to_ary
    @owner.instance_variable_set(:@enabled, false)
    [:x]
  end
end
class Base
  def self.fields = @fields ||= []
  def self.setup = @more = Names.new(self)
  def self.make(name)
    @enabled = true
    fields.concat(@more)
    define_method("#{name}_#{@enabled}") { 1 }
  end
  setup
  make :a
end
p Base.instance_methods(false)
