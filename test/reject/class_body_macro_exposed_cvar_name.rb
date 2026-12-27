# A class-body macro whose class_variable_set name depends on a String exposed
# to yield must not fold the stale bytes at compile time.
class Module
  def capture_name
    name = @name
    ignored = yield
    class_variable_set("@@#{name}", 1)
  end
end

class C
  @name = "#{:a}"
  def self.mutate_name = @name << "b"
  capture_name { mutate_name; nil }
end
p C.class_variable_defined?(:@@ab)
