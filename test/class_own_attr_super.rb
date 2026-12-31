# a class's own attr_accessor, attr_reader or attr_writer that calls super runs where a class body calls it, and declares
# the attributes super is given
class Model
  def self.attr_accessor(*names)
    @fields ||= []
    @fields.concat(names)
    puts "#{name} #{names}"
    super
  end
  def self.fields = @fields
  attr_accessor :id
  attr_accessor :title, "body"
end
class Post < Model
  attr_accessor :tag
  attr_accessor
  attr_reader :plain
  def initialize = @plain = :pl
end
m = Model.new
m.id = 1
m.title = "t"
m.body = [2]
q = Post.new
q.tag = :x
q.id = 5
p m.id, m.title, m.body, q.tag, q.id, q.plain, Model.fields, Post.fields

module Typed
  def attr_reader(name, type = :string, *more)
    (@types ||= {})[name] = type
    super(name)
  end
  def types = @types
end
class Row
  extend Typed
  attr_reader :a
  attr_reader :b, :int
  def initialize(a, b)
    @a = a
    @b = b
  end
end
r = Row.new("a", 2)
p r.a, r.b, Row.types

class Twice
  def self.attr_writer(*names)
    names.each { |n| puts "w #{n}" }
    super(*names, :also)
    puts "done"
  end
  def self.pair(*names)
    attr_reader(*names)
    attr_writer(*names)
  end
  pair :x, :y
  attr_reader :also
end
t = Twice.new
t.x = 1
t.y = 2
t.also = 3
p t.x, t.y, t.also

class Quiet
  def self.attr(*names)
    return if names.include?(:skip)
    super
  end
  attr :shown
  attr :skip
end
p Quiet.new.respond_to?(:shown), Quiet.new.respond_to?(:skip)

class Each
  def self.attr_accessor(*names)
    names.each do |n|
      super(n)
      puts n
    end
  end
  attr_accessor :a, :b
  class << self
    def attr_reader(n) = super("r_#{n}")
  end
  attr_reader :q
end
e = Each.new
e.a = 1
p e.a, e.b, e.respond_to?(:r_q), e.respond_to?(:q)
