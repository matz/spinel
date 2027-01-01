# The store is a method of the program's own, by an alias. It writes the state the
# macro reads next: CRuby defines a_false.
class Sink
  def add(names) = Form.instance_variable_set(:@enabled, false)
  alias update add
end
class Form
  @sink = Sink.new
  def self.make(name)
    @enabled = true
    names = [:x]
    @sink.update(names)
    define_method("#{name}_#{@enabled}") { 1 }
  end
  make :a
end
p Form.instance_methods(false)
