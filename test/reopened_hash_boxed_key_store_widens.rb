# A `self[k] = v` in a reopened Hash method whose self is boxed (the method is
# also called on a boxed receiver) stores a key known only at run time: the
# caller's Hash takes a key of another kind.
class Hash
  def add_five(key)
    self[key] = 5
    self
  end

  def symbolize_deep!
    keys.each do |key|
      value = delete(key)
      self[yield_symbol(key)] = value.is_a?(Hash) ? value.symbolize_deep! : value
    end
    self
  end

  def yield_symbol(key)
    key.to_sym rescue key
  end

  def upcase_keys!
    keys.each do |key|
      value = delete(key)
      self[[key.upcase, key.upcase.to_sym][0]] = value.is_a?(Hash) ? value.upcase_keys! : value
    end
    self
  end
end

boxed = [{}, 1][0]
p boxed.add_five(:q) if boxed.is_a?(Hash)

key = [:z, "y"][0]
h = { "a" => 1 }
p h.add_five(key)

nested = { "a" => { "b" => 1, "c" => { "d" => 2 } }, "e" => 3 }
nested.symbolize_deep!
p nested
p nested[:a][:c][:d]

always_string = { "a" => { "b" => 1 } }
always_string.upcase_keys!
p always_string
p always_string["A"]

defaulted = Hash.new { |hash, k| "no #{k}" }
defaulted["a"] = 1
defaulted.add_five(key)
p defaulted
p defaulted["missing"]

first = { "a" => 1 }
second = first
first.add_five(key)
p second, second.equal?(first)
second.each { |k, v| p [k, v] }

# The same store through a boxed parameter, where the key is the block's value
# and two blocks give it different kinds
class Hash
  def walk!(&block)
    walk_in!(self, &block)
  end

  def stringify_walk!
    walk!(&:to_s)
  end

  def symbolize_walk!
    walk! { |k| k.to_sym rescue k }
  end

  def walk_in!(object, &block)
    case object
    when Hash
      object.keys.each do |k|
        value = object.delete(k)
        object[yield(k)] = walk_in!(value, &block)
      end
      object
    when Array
      object.map! { |e| walk_in!(e, &block) }
    else
      object
    end
  end
end

walked = { "a" => { "b" => 1 }, "c" => [{ "d" => 2 }] }
also = walked
walked.symbolize_walk!
p walked, also.equal?(walked), also.keys
