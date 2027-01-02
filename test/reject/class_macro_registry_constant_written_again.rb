# LIST is written by ||= here, and as an Array only in another module. The store
# runs a method_missing that writes the state the macro reads next: CRuby
# defines a_false.
class Proxy
  def method_missing(*) = Form.instance_variable_set(:@enabled, false)
end
module Other
  LIST = []
end
class Form
  LIST ||= Proxy.new
  def self.make(name)
    @enabled = true
    LIST.push(name)
    define_method("#{name}_#{@enabled}") { 1 }
  end
  make :a
end
p Form.instance_methods(false)
