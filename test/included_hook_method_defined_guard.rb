# An included hook that mixes a module in unless the class already has the
# method: `klass.include M unless klass.method_defined?(:m)`. The guard is
# answered for the class the hook fires on, where it fires, so a capture
# of m on that class (instance_method, bare in an extended module method)
# binds the method the include brought, or the class's own.
module SerializeCastValue
  module ClassMethods
    def compatible? = instance_method(:serialize_cast_value).owner
  end

  module DefaultImplementation
    def serialize_cast_value(value) = value
  end

  def self.included(klass)
    klass.extend(ClassMethods)
    klass.include DefaultImplementation unless klass.method_defined?(:serialize_cast_value)
  end
end

class Value
  include SerializeCastValue
  def serialize(value) = value
end

class IntegerType < Value
  include SerializeCastValue   # inherits the default: the include does not run again
  def serialize_cast_value(value) = value.to_i
end

class Own
  def serialize_cast_value(value) = value.to_s   # its own, before the include: no default
  include SerializeCastValue
end

class Hidden
  private def serialize_cast_value(value) = value   # private: not defined to method_defined?
  include SerializeCastValue
end

p Value.compatible?
p IntegerType.compatible?
p Own.compatible?
p Value.instance_method(:serialize_cast_value).owner
p Value.ancestors.include?(SerializeCastValue::DefaultImplementation)
p Own.ancestors.include?(SerializeCastValue::DefaultImplementation)
p Hidden.ancestors.include?(SerializeCastValue::DefaultImplementation)
p Value.new.serialize_cast_value(1), IntegerType.new.serialize_cast_value("2"), Own.new.serialize_cast_value(3)
