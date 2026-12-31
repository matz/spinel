# A class's macro that takes a class, as an argument or a parameter's default,
# and keeps it, runs where the class body calls it.
class Base
  KIND = Float
  def self.fields = @fields ||= {}
  def self.field(name, type = String, default: nil, **opts)
    fields[name] = [type, default, opts]
    define_method(name) { instance_variable_get("@#{name}") || default }
    define_method("#{name}=") do |v|
      raise TypeError, "#{name}: #{type}" unless v.is_a?(type)
      instance_variable_set("@#{name}", v)
    end
  end
  def self.column(name, type = KIND)
    add(name, type)
  end
  def self.add(name, type = Integer, more = Symbol)
    (@columns ||= []) << [name, type, more]
    puts "#{name} #{type}"
    attr_reader name
  end
  def self.columns = @columns
end
class User < Base
  field :name
  field :age, Integer, default: 3
  field :tags, Array, default: [], x: 1
  column :c
  column :d, Hash
  add :e
  def initialize = @c = 4
end
u = User.new
u.name = "a"
p u.name, u.age, u.tags, u.c, u.d, User.fields, User.columns
begin
  u.age = "x"
rescue TypeError => e
  puts e.message
end
