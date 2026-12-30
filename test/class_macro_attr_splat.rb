# a class method that hands its names on to attr_* with a splat, called in a class body, declares them
class Model
  def self.fields(*names)
    @fields ||= []
    @fields.concat(names)
    attr_reader(*names)
    attr_writer(*names)
  end
  def self.list = @fields
  def self.flags(*names) = attr_accessor(*names)
  def self.lead(first, *rest)
    puts "lead #{first} #{rest.inspect}"
    attr_accessor first, *rest
  end
  def self.quiet(*names)
    attr_reader(*names)
    private(*names)
  end
  def self.none(*names) = attr_accessor(*names)
  fields :a, :b
  fields :c
  flags :d, "e"
  lead :f, :g, :h
  lead :i
  quiet :z
  none
  def initialize
    @z = 26
  end
  def zed = z
end
m = Model.new
m.a = 1
m.b = "two"
m.c = [3]
m.d = 4.5
m.e = nil
m.f = m.g = m.h = 6
m.i = :i
p m.a, m.b, m.c, m.d, m.e, m.f, m.g, m.h, m.i, Model.list, m.zed
begin
  m.z
rescue NoMethodError => e
  puts e.message
end
module Attrs
  def track(*names)
    (@tracked ||= []).push(*names)
    attr_accessor(*names)
  end
  def tracked = @tracked
end
class Person
  extend Attrs
  track :name, :age
  def initialize(n, a)
    self.name = n
    self.age = a
  end
end
class Emp < Person
  track :boss
end
e = Emp.new("Ann", 30)
e.boss = Person.new("Bo", 50)
p e.name, e.age, e.boss.name, Person.tracked, Emp.tracked
p Person.new("C", 1).respond_to?(:boss), e.respond_to?(:boss=)

class Mixed
  def self.x(*names)
    names << :extra
    attr_accessor(*names)
    names.clear
  end
  def self.y(*names) = attr_accessor(*names, :tail, "c2")
  def self.z(*names, only: nil)
    attr_reader(*names) if only.nil?
    attr_writer(*names) unless only == :r
  end
  x :a, :b
  y :c
  z :d
  z :g, only: :w
end
mx = Mixed.new
mx.a = 1; mx.b = 2; mx.extra = 3; mx.c = 4; mx.tail = 5; mx.c2 = 6; mx.d = 7; mx.g = 8
p mx.a, mx.b, mx.extra, mx.c, mx.tail, mx.c2, mx.d, mx.respond_to?(:g), mx.instance_variables.sort

class Named
  NAMES = %i[p q].freeze
  def self.x(names) = attr_accessor(*names)
  def self.on_class(*names)
    singleton_class.attr_accessor(*names)
  end
  class << self
    def w(*names)
      attr_writer(*names)
      names
    end
  end
  x NAMES
  x [:r, "s"]
  on_class :conf
  w :t
end
nm = Named.new
nm.p = 1; nm.q = 2; nm.r = 3; nm.s = 4; nm.t = 5
Named.conf = 9
p nm.p, nm.q, nm.r, nm.s, Named.conf, nm.respond_to?(:t)
