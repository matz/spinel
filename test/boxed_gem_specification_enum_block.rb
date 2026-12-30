# Gem::Specification, another class, a module and collections through one call with a block.
class Bare; end
module Plain; end
class MySpec < Gem::Specification; end

REGISTRY = [Gem::Specification, MySpec]

# (of the registry, whatever gems it holds, the class of the answer alone)
def show(name, x)
  r = yield
  r = r == true || r == false ? :boolean : r.class if REGISTRY.include?(x)
  p [name, r]
rescue NoMethodError => e
  puts "#{name}: #{e.message}"
end

[Gem::Specification, MySpec, Bare, Plain, [1, nil, 3], { 1 => 2 }].each do |x|
  show(:flat_map, x) { x.flat_map { |v| [v, v] } }
  show(:any?, x) { x.any? { |v| v } }
  show(:all?, x) { x.all? { |v| v } }
  show(:count, x) { x.count { |v| v } }
  show(:group_by, x) { x.group_by { |v| v.class } }
  show(:partition, x) { x.partition { |v| v } }
  show(:take_while, x) { x.take_while { |v| v } }
  show(:drop_while, x) { x.drop_while { |v| v } }
  show(:find_none, x) { x.find { |_v| false } }
  show(:nested, x) { x.flat_map { |v| [v].flat_map { |w| [w].any? { |z| z } ? [w] : [] } } }
end
