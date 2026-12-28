# A to_proc on a parameter converts a Symbol where a call that reaches the method passes one. A call of the same name on a class,
# or on an object of one, that is not the module's reaches neither its module method nor its instance method.
module Store
  def self.load(source, pr = nil) = pr ? source.map(&pr.to_proc) : source
  def self.fold(source, pr = nil) = pr ? pr.to_proc.call(source) : source
end

module Named
  def pick(list, by = nil) = by ? by.to_proc.call(list) : list
end

class Pages
  def self.load(rel, direction = nil) = direction == :after ? rel.last : rel.first
  def load(rel, direction = nil) = [rel.size, direction]
end

class Shelf
  include Named
end

class Tool
  extend Named
end

p Pages.load([1, 2, 3], :after)
all = [Pages.new, Shelf.new]
p all[ARGV.size].load([1, 2], :before)
p Store.load([1, 2], proc { |v| v + 1 }), Store.load([3])
p Store.fold([4, 5], :last), Store.fold([6], nil)
p Shelf.new.pick([7, 8], :first), Tool.pick([9, 10], :last)
