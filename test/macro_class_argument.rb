# A macro that decides on the class it is given (`field :id, Integer`): by
# ==, !=, equal?, <=, is_a?, case, include? of a list, or the class's name,
# where the class body calls it.

class Base1
  def self.field(name, type)
    if type == Integer
      define_method(name) { 1 }
    else
      define_method(name) { "s" }
    end
  end
  field :a, Integer
  field :b, String
end
p Base1.new.a, Base1.new.b

class Base2
  def self.field(name, type)
    case type.to_s
    when "Integer" then define_method(name) { 1 }
    else define_method(name) { "s" }
    end
  end
  field :a, Integer
  field :b, String
end
p Base2.new.a, Base2.new.b

class Base3
  def self.field(name, type)
    if type <= Numeric
      define_method(name) { 1 }
    else
      define_method(name) { "s" }
    end
  end
  field :a, Integer
  field :b, String
end
p Base3.new.a, Base3.new.b

class Base4
  def self.field(name, type: String)
    define_method("#{name}=") do |v|
      raise TypeError, "#{name} wants #{type}" unless v.is_a?(type)
      instance_variable_set("@#{name}", v)
    end
    define_method(name) { instance_variable_get("@#{name}") }
    define_method("#{name}?") { !!instance_variable_get("@#{name}") } if type == TrueClass
  end
end
class U < Base4
  field :a, type: Integer
  field :b
  field :c, type: TrueClass
end
u = U.new
u.a = 3
begin; u.b = 3; rescue TypeError => e; puts e.message; end
u.c = true
p u.a, u.b, u.c?

class Base5
  def self.field(name, type)
    if [Integer, Float].include?(type)
      define_method(name) { 1 }
    else
      define_method(name) { "s" }
    end
  end
  field :a, Integer
  field :b, String
end
p Base5.new.a, Base5.new.b

class Base6
  def self.field(name, type)
    if type.equal?(Integer) || type == Float
      attr_accessor name
    elsif type.is_a?(Class) && type != String
      define_method(name) { type.new }
    end
  end
  field :a, Integer
  field :b, Array
end
b6 = Base6.new
b6.a = 4
p b6.a, b6.b

class Base7
  KINDS = [Integer, Float]
  def self.field(name, type, **opts)
    case type
    when Symbol, String
      define_method(name) { type.to_s }
    when Class
      define_method(name) { type.name.downcase }
    when nil
      define_method(name) { nil }
    end
    if opts[:null] == false
      define_method("#{name}!") { opts[:null] }
    end
  end
  field :a, Integer
  field :b, :sym
  field :c, "str", null: false
  field :d, nil
end
b7 = Base7.new
p b7.a, b7.b, b7.c, b7.d, b7.c!
p b7.respond_to?(:a!)

class Base8
  def self.field(name, type)
    attr_reader name
    if type == Integer
      define_method("#{name}=") { |v| instance_variable_set("@#{name}", Integer(v)) }
    elsif type == Float
      define_method("#{name}=") { |v| instance_variable_set("@#{name}", Float(v)) }
    elsif type == Array || type < Struct
      define_method("#{name}=") { |v| instance_variable_set("@#{name}", v.to_a) }
    else
      define_method("#{name}=") { |v| instance_variable_set("@#{name}", v.to_s) }
    end
  end
end
class User8 < Base8
  field :id, Integer
  field :rate, Float
  field :name, String
  field :tags, Array
end
u = User8.new
u.id = "12"; u.rate = "1.5"; u.name = :bob; u.tags = { a: 1 }
p u.id, u.rate, u.name, u.tags

class Base9
  def self.field(name, type)
    cast = type == Integer ? :to_i : :to_s
    define_method(name) { |v| v.public_send(cast) }
    alias_method "#{name}?", name if type != String
  end
  field :a, Integer
  field :b, String
end
b9 = Base9.new
p b9.a("3"), b9.b(4), b9.a?("9"), b9.respond_to?(:b?)

class Base10
  def self.field(name, type = String, default: nil)
    if type == String && default.is_a?(Integer)
      raise ArgumentError, "bad default"
    end
    if default.nil?
      define_method(name) { type.name }
    else
      define_method(name) { default }
    end
  end
  field :a
  field :b, Integer, default: 3
  field :c, Hash
  begin
    field :d, String, default: 4
  rescue ArgumentError => e
    p e.message
  end
end
p Base10.new.a, Base10.new.b, Base10.new.c, Base10.new.respond_to?(:d)

class Base11
  def self.field(name, type)
    unless [String, Symbol, Integer].include?(type)
      define_method(name) { :other }
      return
    end
    define_method(name) { type }
  end
  field :a, Integer
  field :b, Float
  field :c, Comparable
end
p Base11.new.a, Base11.new.b, Base11.new.c

class Base12
  def self.field(name, type = Integer)
    if type == Integer
      define_method(name) { 1 }
    else
      define_method(name) { "s" }
    end
  end
  field :a
  field :b, String
end
p Base12.new.a, Base12.new.b
