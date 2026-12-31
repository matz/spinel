# A class macro adds an object to a registry with concat or update before it
# defines its methods. The object's to_ary or to_hash is the program's own.
class Names
  def initialize(*names) = @names = names
  def to_ary
    puts "to_ary"
    @names
  end
end
class Opts
  def to_hash = { once: true }
end

class Form
  def self.fields = @fields ||= []
  def self.opts = @opts ||= {}
  def self.fields_of(*names)
    fields.concat(names)
    opts.update({ size: names.size })
    names.each { |n| define_method("#{n}?") { self.class.fields.include?(n) } }
  end
  fields_of :a, :b
  fields.concat(Names.new(:x, :y))
  opts.update(Opts.new)
end
p Form.new.a?, Form.new.b?, Form.fields, Form.opts

# another class has a to_str, which no name in the registry has
class SafeString
  def initialize(s) = @s = s
  def to_str = @s
end
class Hooks
  def self.all = @all ||= []
  def self.on(name)
    all << name
    define_method("on_#{name}") { name }
  end
  def self.many(*names)
    all.concat(names)
    names.each { |n| define_method("#{n}?") { n } }
  end
  on :update
  on :push
  many :append, :store
end
p Hooks.all, Hooks.new.on_update, Hooks.new.append?, "a" + SafeString.new("b")
