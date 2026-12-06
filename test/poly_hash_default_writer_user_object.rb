# Hash#default= with a user object on a Hash a method of a reopened Set
# builds and returns through a `&:type` block (Active Model's
# attribute_types: the Hash AttributeSet#cast_types returns gets a default
# type)
class V
  attr_reader :type

  def initialize(type)
    @type = type
  end
end

class Row
  def initialize(indexes, row)
    @indexes = indexes
    @row = row
  end

  def transform_values
    result = {}
    @indexes.each { |name, index| result[name] = yield(@row[index]) }
    result
  end
end

class Set
  def initialize(attributes)
    @attributes = attributes
  end

  def cast_types
    @attributes.transform_values(&:type)
  end
end

DEFAULT = V.new(nil)

def attribute_types(set)
  hash = set.cast_types
  hash.default = DEFAULT
  hash
end

types = attribute_types(Set.new(Row.new({ "foo" => 0 }, [V.new(1)])))
p types["foo"]
p types["bar"].equal?(DEFAULT)

def writes(set)
  hash = set.cast_types
  w = (hash.default = DEFAULT)
  x = hash.store("k", DEFAULT)
  [w.equal?(DEFAULT), x.equal?(DEFAULT), hash["none"].equal?(DEFAULT), hash.size]
end
p writes(Set.new(Row.new({ "a" => 0, "b" => 1 }, [V.new(1), V.new(2)])))
