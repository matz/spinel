# A class macro, or a class body, that gives attr_* its names in a `for` loop
# or through `&method(:attr_accessor)`.
class Row
  def self.fields(*names)
    for n in names
      next if n == :skip
      puts n
      attr_accessor n
    end
    for n in names do define_method("#{n}?") { true } end
  end
  def self.readers(*names)
    names.each(&method(:attr_reader))
  end
  fields :a, :skip, :b
  readers :c, :d
  for w in [:e, "f"] do attr_accessor w end
  [:g].each(&method(:attr_writer))
  def initialize = @c = 3
end
r = Row.new
r.a = 1
r.b = 2
r.e = 5
r.g = 7
p r.a, r.b, r.c, r.d, r.e, r.f, r.a?, r.skip?, r.respond_to?(:skip), r.respond_to?(:g)

class Loud
  def self.attr_accessor(name)
    puts "own #{name}"
    super
  end
  def self.fields(*names)
    names.each(&method(:attr_accessor))
  end
  fields :x, :y
end
l = Loud.new
l.x = 1
p l.x, l.y
