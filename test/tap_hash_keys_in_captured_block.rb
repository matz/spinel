# `{}.tap { |h| list.each { |k| h[k] = v } }` where the program has an `each`
# of its own the list could be: the block is wrapped, the hash keeps its keys.
class Bag
  include Enumerable
  def initialize(a) = @a = a

  def each(&b)
    @a.each { |x| b.call(x) }
    self
  end

  def &(o) = Bag.new(@a & o.to_a)
end

class Item
  KEYS = [:name, :size].freeze
  def self.keys = KEYS
  def name = "item"
  def size = 3

  def deconstruct_keys(keys)
    wanted = (keys.is_a?(Bag) ? keys : Item.keys) & keys
    {}.tap do |values|
      wanted.each do |key|
        values[key] = case key
        when :name then name
        when :size then size
        else key
        end
      end
    end
  end
end

puts Bag.new([1, 2]).&([2]).to_a.size
h = Item.new.deconstruct_keys([:name, :size])
puts h[:name], h[:size], h.size
puts Item.new.deconstruct_keys(Bag.new([1, "b"])).keys.map(&:to_s).join(",")
case Item.new
in { name: "item", size: Integer => n }
  puts "matched #{n}"
end

def lists(x) = [].tap { |out| (x.is_a?(Bag) ? x : [x]).each { |v| out << v; out << v.to_s } }
puts lists(5).size, lists(Bag.new([:a, 2.5])).map(&:to_s).join(",")
