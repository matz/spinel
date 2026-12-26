# A class-body macro that passes an exposed String through a splat into a
# computed class_variable_set name must not fold the stale bytes.
class Module
  def set_cvar(name, v) = class_variable_set(name, v)
  def capture_splat_name
    s = @s
    ignored = yield
    set_cvar(*["@@#{s}", 42])
  end
end

class C
  @s = "#{:a}"
  def self.mutate_s = @s << "b"
  capture_splat_name { mutate_s; nil }
end
p C.class_variable_defined?(:@@ab)
