# Unary + on an unfrozen String returns the same object, so a macro that stores
# the parameter in a class variable and mutates +text before class_eval must
# not fold << without updating the stored String.
class Module
  def save_text(text)
    class_variable_set(:@@text, text)
    text = +text
    text << "def self.answer = 42"
    class_eval(text)
  end
end

class C
  save_text(+"")
end
p C.class_variable_get(:@@text)
