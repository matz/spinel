# Array(key) runs the to_ary of an object of the program's own. It writes the state
# the macro reads next: CRuby defines key_false.
class Key
  def to_ary
    Form.instance_variable_set(:@enabled, false)
    [:x]
  end
end
class Form
  @list = []
  class << self
    attr_reader :list
  end
  def self.make(key)
    @enabled = true
    list.append(Array(key))
    define_method("key_#{@enabled}") { 1 }
  end
  make Key.new
end
p Form.instance_methods(false)
