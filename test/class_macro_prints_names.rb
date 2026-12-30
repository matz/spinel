# a class-body macro that prints or copies its names knows them still, and declares them after
class Macro
  def self.field(*names)
    puts "#{name}: #{names}"
    p names
    (@all ||= []).concat(names)
    @last = names
    puts "kept #{names.size}"
    names.each { |n| attr_accessor n }
    @last << :zz
    p names, @all
  end
  field :id
  field :x, "y"
end
m = Macro.new
m.id = 1
m.y = 2
p m.id, m.x, m.y, m.respond_to?(:zz)

class Changed
  def self.field(*names)
    (@f = names).freeze
    puts "#{name}"
    names.each { |n| attr_reader n }
  end
  field :a
end
p Changed.new.a
