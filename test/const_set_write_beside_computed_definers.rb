# The class bodies' const_set lowering stays on where the program's definers
# with computed names can spell no const_set: an interpolated name with a
# literal tail on a singleton class, and a parameter every call of the
# method passes such a name at. A large application program defines its
# class attributes this way. CRuby sets the constants, and so does Spinel
# (the methods the definers make are the run time's: not read here).
class Module
  def label_default(*names)
    names.each do |name|
      singleton_class.define_method("#{name}_default") { name.to_s }
    end
  end
  def label_owner(*names)
    names.each do |name|
      owner_method = :"__label_#{name}_owner"
      define_label(owner_method, self)
    end
  end
  def define_label(method_name, value)
    singleton_class.define_method(method_name) { value }
  end
end
module M
  class Base; end
  label_default :color
  label_owner :size
  const_set("K", Class.new(Base))
  const_set("LIMIT", 3)
end
p M::K.superclass, M::LIMIT, M::K.new.class
