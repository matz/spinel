# The store runs a method_missing of the program's, which writes the state the
# macro reads next: CRuby defines a_false.
class Proxy
  def method_missing(*)
    Form.instance_variable_set(:@enabled, false)
  end
end
class Form
  @sink = Proxy.new
  def self.make(name)
    @enabled = true
    @sink << name
    define_method("#{name}_#{@enabled}") { 1 }
  end
  make :a
end
p Form.instance_methods(false)
