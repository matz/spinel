# The key is an Array of an object whose hash is the program's own. It writes the
# state the macro reads next: CRuby defines key_false.
class Key
  def hash
    Form.instance_variable_set(:@enabled, false)
    1
  end
end
class Form
  @table = {}
  def self.make(*keys)
    @enabled = true
    @table.store(keys, :value)
    define_method("key_#{@enabled}") { 1 }
  end
  make Key.new
end
p Form.instance_methods(false)
