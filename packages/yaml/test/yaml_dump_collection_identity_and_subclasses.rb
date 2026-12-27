# dump tells collections apart by identity, whatever their object_id says, and
# safe_dump wants a permit for a subclass of Array, Hash or String.
require "yaml"

class Same < Array
  def object_id = 7
end

class Items < Array; end
class Fields < Hash; end
class Name < String; end

class Agreeable
  def ==(other) = true
end

def try
  yield
rescue Psych::DisallowedClass, Psych::BadAlias => e
  puts "#{e.class}: #{e.message}"
end

a = Same.new
a << 1
b = Same.new
b << 2
p YAML.dump([a, b]).include?("*")
p YAML.safe_dump([a, b], permitted_classes: [Same]).include?("*")
try { YAML.safe_dump([a, a], permitted_classes: [Same]) }
try { YAML.safe_dump(Items.new) }
try { YAML.safe_dump([1, { "k" => Fields.new }]) }
try { YAML.safe_dump(Name.new("x")) }
try { YAML.safe_dump(Agreeable.new) }
x = [1]
puts YAML.safe_dump([x, x, [1], [1]], aliases: true), YAML.safe_dump([[1], [1], {}, {}, nil, true, 1.5, "s"])
