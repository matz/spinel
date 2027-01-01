# The index is an object whose to_int is the program's own. It writes the state the
# macro reads next: CRuby defines key_false.
class Key
  def to_int
    Form.instance_variable_set(:@enabled, false)
    0
  end
end
class Form
  @list = []
  class << self
    attr_reader :list
  end
  def self.make(key)
    @enabled = true
    list[key] = :value
    define_method("key_#{@enabled}") { 1 }
  end
  make Key.new
end
p Form.instance_methods(false)
