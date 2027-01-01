# A Hash has no append, so the store runs the method_missing the program gives
# Hash. It writes the state the macro reads next: CRuby defines a_false.
class Hash
  def method_missing(*) = Form.instance_variable_set(:@enabled, false)
end
class Form
  @table = {}
  def self.make(name)
    @enabled = true
    @table.append(name)
    define_method("#{name}_#{@enabled}") { 1 }
  end
  make :a
end
p Form.instance_methods(false)
