# Computed instance_variable_set / instance_variable_get on a boxed user-class
# instance (triggers SP_TU_BIVAR_USER) and on a built-in Array as a control.
class BoxedHolder
  def initialize(v)
    @v = v
  end
end

vals = [BoxedHolder.new(1), [10, 20]]
name = "@dyn_#{1 + 1}"
vals.each_with_index do |obj, i|
  obj.instance_variable_set(name, (i + 1) * 100)
  p [obj.instance_variable_defined?(name), obj.instance_variable_get(name)]
end
