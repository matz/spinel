# A class's own class method named attr_accessor, attr_reader or attr: a
# call in a class body runs that method, which declares nothing here. The
# builtin declares the attributes ahead of the method's definition, in
# other classes and in `class << self`.
class Base
  attr_reader :first

  class << self
    attr_accessor :count

    def attr_accessor(*names)
      names.each { |name| puts "accessor #{name}" }
    end
  end

  def self.attr_reader(name)
    puts "reader #{name}"
    42
  end
end

class Kid < Base
  attr_accessor :color, :size
  answer = attr_reader :shape
  p answer
  self.attr_accessor "tone"
  attr_writer :plain
end

module Quiet
  def attr(*names)
    puts "attr #{names.inspect}"
  end
end

class Extended
  extend Quiet
  attr :left, :right
end

class Free
  attr_reader :x
  attr_accessor :y

  def attr_writer(value)
    value
  end
  attr_writer :z
end

kid = Kid.new
p kid.respond_to?(:color), kid.respond_to?(:color=), kid.respond_to?(:shape), kid.respond_to?(:tone)
p kid.respond_to?(:plain=), kid.first
p Extended.new.respond_to?(:left), Extended.instance_methods(false)
Base.count = 2
Base.attr_reader(:q)
free = Free.new
free.y = 1
free.z = 3
p Base.count, free.x, free.y, free.respond_to?(:z=)

# A method that only wraps `super` (Thor's form) leaves the attributes made.
module Quietly
  def no_commands = yield
  def attr_accessor(*)
    no_commands { super }
  end
end
class Wrapped
  extend Quietly
  attr_accessor :level
end
wrapped = Wrapped.new
wrapped.level = 3
p wrapped.level

# Reached by an alias, made by define_method, and calling a helper whose name
# another class's method with `super` also has.
class Noted
  class << self
    def note(*names) = puts("note #{names.inspect}")
    alias attr_reader note
  end
end
class NotedKid < Noted
  attr_reader :n
end
module Defined
  define_method(:attr_writer) { |*names| puts "defined #{names.inspect}" }
end
class Parent
  def self.audit = 0
end
class Elsewhere < Parent
  def self.audit = super + 1
end
class Audited
  extend Defined
  def self.audit = 7
  def self.attr_reader(*) = puts("audit #{audit}")
  attr_writer :w
  attr_reader :v
end
p NotedKid.new.respond_to?(:n), Audited.new.respond_to?(:w=), Audited.new.respond_to?(:v)
p Elsewhere.audit

# A method that hands self to code it does not show keeps the attribute.
class Hooked
  @hook = proc { |klass, name| klass.send(:attr_reader, name) }
  class << self; attr_accessor :hook; end
  def self.attr_accessor(name) = Hooked.hook.call(self, name)
end
class HookedKid < Hooked
  attr_accessor :tint
  def initialize = @tint = 3
end
p HookedKid.new.respond_to?(:tint), HookedKid.new.tint

# nine aliases between the name and the method that runs
class Chain
  class << self
    def chain_note(name) = puts("chain #{name}")
    alias a1 chain_note
    alias a2 a1
    alias a3 a2
    alias a4 a3
    alias a5 a4
    alias a6 a5
    alias a7 a6
    alias a8 a7
    alias a9 a8
    alias attr_reader a9
  end
end

class ChainKid < Chain
  attr_reader :far
end
p ChainKid.new.respond_to?(:far)
