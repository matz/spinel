# PP#seplist takes the method that walks the list, as the pretty_print of a
# class with key and value pairs passes it.
require "pp"

class Settings
  def initialize(pairs)
    @pairs = pairs
  end

  def pretty_print(q)
    q.group(1, "<", ">") do
      q.seplist(@pairs, nil, :each_pair) do |k, v|
        q.text k.to_s
        q.text "="
        q.pp v
      end
    end
  end
end

# an each_pair of the program, which needs its block
class Sorted
  def initialize(pairs)
    @pairs = pairs
  end

  def each_pair
    @pairs.keys.sort.each { |k| yield k, @pairs[k] }
  end

  def pretty_print(q)
    q.group(1, "{", "}") do
      q.seplist(self, nil, :each_pair) { |k, v| q.pp k; q.text ": "; q.pp v }
    end
  end
end

class Items
  def initialize(list)
    @list = list
  end

  def pretty_print(q)
    q.group(1, "(", ")") do
      q.seplist(@list, -> { q.text ";" }) { |v| q.pp v }
    end
  end
end

class Plain
  def pretty_print(q)
    q.group(1, "[", "]") { q.seplist([1, [2, 3], nil]) { |v| q.pp v } }
  end
end

pp Settings.new({ a: 1, "b" => [2, 3] })
pp Items.new([1, "two", :three])
pp Plain.new
pp({ 1 => 2 })
pp Sorted.new({ "b" => 1, "a" => nil })
