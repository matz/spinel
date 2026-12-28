# A class method a class body calls whose loop defines a method for each
# name and does something else in each round: a store of the name, output.
class Fields
  def self.fields = @fields ||= []
  TAGS = []
  @types = {}
  class << self; attr_reader :types; end

  def self.field(*names, type: :any, note: "none")
    names.each do |n|
      next if n == :skip
      key = "k_#{n}"
      fields << n
      TAGS << "#{key}!"
      @types[n] = [type, note]
      puts "field #{n}"
      define_method(n) { @data[n] }
      define_method("#{n}=") { |v| @data[n] = v }
    end
    done = :done
    fields << done
  end
  field :name
  field :age, :skip, :size, type: :int, note: "number"
  def initialize = @data = {}
end
f = Fields.new
f.name = "x"
f.age = 3
p f.name, f.age, f.size, Fields.fields, Fields::TAGS, Fields.types

# a block kept in a round reads that round's name; a loop in a loop
class Grid
  def self.cells = @cells ||= []
  def self.grid(*names)
    names.each do |n|
      [1, 2].each do |k|
        cells << [n, k]
        define_method("#{n}#{k}") { [k, n] }
      end
      cells << -> { n }
    end
  end
  grid :a, :b
end
p Grid.new.a1, Grid.new.b2
p Grid.cells.map { |c| c.is_a?(Array) ? c : c.call }

# the String a round changes names the next round's method
class Grown
  def self.make(*names, tag: +"t")
    names.each do |n|
      tag << "z"
      define_method("#{n}_#{tag}") { n }
    end
  end
  make :a, :b
end
p Grown.instance_methods(false).sort
