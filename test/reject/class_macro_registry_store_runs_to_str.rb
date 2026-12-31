# << asks its argument for to_str, the program's own of Array. It writes the state
# the macro reads next: CRuby defines a_false.
class Array
  def to_str
    Form.instance_variable_set(:@enabled, false)
    "x"
  end
end
class Form
  @text = +""
  def self.make(name)
    @enabled = true
    names = [:x]
    @text << names
    define_method("#{name}_#{@enabled}") { 1 }
  end
  make :a
end
p Form.instance_methods(false)
