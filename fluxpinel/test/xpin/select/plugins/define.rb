# The interpreter runs this file. It calls the methods that the
# define_method calls of the program made.
item = Shop::Item.new(5)
p item.made_at, item.sold_at(2)
p item.double_it, item.triple_it
fields = Fields.new
p Fields.list.map { |kind| fields.send("#{kind}_field") }
p NAMES.map { |name| item.respond_to?("#{name}_at") }
p Tag.new.made_unit, Tag.instance_methods(false)
p RuntimeError.ancestors.take(3), Refused.ancestors.take(4), FrozenError.superclass
