# An enum_own arm whose receiver narrowed to an Array is emitted as the
# array's own each_with_index and answers it unboxed, while the boxed
# conditional holding the arm (its other arm is the generic Enumerable copy)
# stores a boxed value. The arm's value must be boxed for that result slot.

Result = Struct.new(:valid, :nested, :annotation)

class Schema
  def initialize(parsed)
    @parsed = parsed
  end

  attr_reader :parsed

  def join_location(a, b) = a

  def result(instance, il, kl, valid, nested = nil, annotation: nil)
    Result.new(valid, nested, annotation)
  end

  def validate_instance(instance, il, kl, context)
    nested = []
    valid = true
    @parsed.each do |keyword, keyword_instance|
      next unless keyword_result = keyword_instance.validate(instance, il, join_location(kl, keyword), context)
      valid &&= keyword_result.valid
      nested << keyword_result
    end
    result(instance, il, kl, valid, nested)
  end
end

class Keyword
  def initialize(value)
    @value = value
    @parsed = parse
  end

  attr_reader :value, :parsed

  def parse = @value

  def result(instance, il, kl, valid, nested = nil, annotation: nil)
    Result.new(valid, nested, annotation)
  end

  def validate(instance, il, kl, context)
    nil
  end

  def join_location(a, b) = a
end

class IntKeyword < Keyword
  def parse = 5

  def validate(instance, il, kl, context)
    result(instance, il, kl, instance.is_a?(Integer))
  end
end

class StringKeyword < Keyword
  def parse = "string"

  def validate(instance, il, kl, context)
    result(instance, il, kl, instance.is_a?(String))
  end
end

class OtherKeyword < Keyword
  def validate(instance, il, kl, context)
    result(instance, il, kl, true)
  end
end

class Contains < Keyword
  def parse
    Schema.new({ "int" => IntKeyword.new(1) })
  end

  def validate(instance, instance_location, keyword_location, context)
    return result(instance, instance_location, keyword_location, true) unless instance.is_a?(Array)

    nested = instance.map.with_index do |item, index|
      parsed.validate_instance(item, join_location(instance_location, index.to_s), keyword_location, context)
    end

    annotation = []
    nested.each_with_index do |nested_result, index|
      annotation << index if nested_result.valid
    end

    result(instance, instance_location, keyword_location, annotation.size >= 1, nested, annotation: annotation)
  end
end

def build(extra)
  keywords = { "contains" => Contains.new(0) }
  keywords["other"] = OtherKeyword.new(3) if extra
  Schema.new(keywords)
end

values = [[1, "a", :sym], { "a" => 1 }, "str", 3, nil, 1..3]
values.each do |value|
  result = build(false).validate_instance(value, "", "", nil)
  p [result.valid, result.annotation]
  result = build(true).validate_instance(value, "", "", nil)
  p [result.valid, result.annotation]
end

p Contains.new(0).validate([1, "a", 2], "", "", nil).annotation
p Contains.new(0).validate({ "a" => 1 }, "", "", nil).annotation
