# concat asks each argument for to_ary, here of an object the macro is given. It
# writes the state the macro reads next: CRuby defines key_false.
class Names
  def to_ary
    Form.instance_variable_set(:@enabled, false)
    [:x]
  end
end
class Form
  @list = []
  def self.make(*args)
    @enabled = true
    @list.concat(*args)
    define_method("key_#{@enabled}") { 1 }
  end
  make Names.new
end
p Form.instance_methods(false)
