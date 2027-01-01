# A macro that decides on a class of the program's, an exception's
# superclass, one a Hash or a rest parameter holds, or one another macro
# answers about; a method it defines in a loop reads the class.

class AppError < StandardError; end
class Fatal < AppError; end
class Base1
  def self.on(name, err)
    if err <= AppError
      define_method(name) { "app #{err}" }
    elsif err < StandardError
      define_method(name) { "std #{err}" }
    elsif err <= Exception
      define_method(name) { "exc" }
    else
      define_method("no_#{name}") { "no" }
    end
  end
  on :a, Fatal
  on :b, ArgumentError
  on :c, Exception
  on :d, String
  on :e, AppError
  on :f, StandardError
end
b1 = Base1.new
p b1.a, b1.b, b1.c, b1.no_d, b1.e, b1.f

module Types
  class Text; end
  class Num; end
end
class Base2
  def self.field(name, type)
    if type == Types::Text
      define_method(name) { :text }
    elsif type == ::Types::Num
      define_method(name) { :num }
    else
      define_method(name) { type.name }
    end
  end
  field :a, Types::Text
  field :b, Types::Num
  field :c, String
end
b2 = Base2.new
p b2.a, b2.b, b2.c

class Base3
  def self.field(name, type)
    @types ||= {}
    @types[name] = type
    if type != String
      define_method(name) { self.class.types[name] }
    end
  end
  def self.types = @types
  field :a, Integer
  field :b, String
end
p Base3.new.a, Base3.types, Base3.new.respond_to?(:b)

class Base4
  def self.field(name, *types)
    if types.include?(Integer)
      define_method(name) { 1 }
    elsif types.first == String
      define_method(name) { "s" }
    end
  end
  field :a, String, Integer
  field :b, String
end
p Base4.new.a, Base4.new.b

class Base5
  def self.fields(h)
    h.each do |name, type|
      if type == Integer
        define_method(name) { 1 }
      else
        define_method(name) { type.name }
      end
    end
  end
  def self.kw(**h)
    h.each { |name, type| attr_accessor name if type == String }
  end
  fields a: Integer, b: String
  kw x: String, y: Integer
end
b5 = Base5.new
p b5.a, b5.b, b5.respond_to?(:x), b5.respond_to?(:y)

class Base6
  def self.field(name, type)
    helper(name, type)
  end
  def self.helper(name, type)
    return unless ok?(type)
    define_method(name) { type.name }
  end
  def self.ok?(type) = type == Integer || type == String
  field :a, Integer
  field :b, Float
end
p Base6.new.a, Base6.new.respond_to?(:b)

class Base7
  def self.fields(opts, type)
    opts.each do |name|
      define_method(name) { type }
    end
    type = String
  end
  fields %i[a b], Integer
end
b7 = Base7.new
p b7.a, b7.b

class Base8
  def self.fields(h)
    h.each do |name, type|
      define_method(name) { type.name }
    end
  end
  fields a: Integer, b: String
end
b8 = Base8.new
p b8.a, b8.b
