# A Hash built by a block reaches an inline-RBS Hash[String, Integer]
# parameter through a method whose parameter is a union.
class Array
  def index_with
    to_h { |elem| [elem, yield(elem)] }
  end
end

class Extended
  #: (Hash[String, Integer], Hash[String, Integer]) -> void
  def initialize(indexes, extra)
    @indexes = indexes
    @extra = extra
  end

  def [](column)
    @indexes[column] || @extra[column]
  end
end

class Builder
  #: (Hash[String, Integer] | Extended, Array[String]) -> (Hash[String, Integer] | Extended)
  def wrap(indexes, names)
    n = 10
    Extended.new(indexes, names.index_with { n += 1 })
  end
end

h = ["id"].index_with { 0 }
e = Builder.new.wrap(h, ["foo", "bar"])
p e["id"]
p e["foo"]
p e["bar"]
p e["baz"]
