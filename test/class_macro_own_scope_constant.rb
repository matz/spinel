# a macro and the methods it makes by a computed name read constants the class body does not see
module Lib
  UNITS = { km: 1000, m: 1 }
  def unit(name)
    define_method("in_#{name}") { @v / UNITS[name] }
  end
end
class Len; extend Lib; def initialize(v) = @v = v; unit :km; unit :m; end
p Len.new(5000).in_km, Len.new(7).in_m

# in a loop, beside a store into one
module Fields
  TABLE = {}
  Entry = Struct.new(:owner, :name)
  def field(*names)
    names.each do |n|
      TABLE[n] = Entry.new(name, n)
      define_method("get_#{n}") { 1 }
    end
  end
end
class Rec; extend Fields; field :a, :b; end
p Rec.new.get_a, Fields::TABLE.size, Fields::TABLE[:a].owner

# an exception class and a limit
module Limits
  class Bad < StandardError; end
  LIMIT = 3
  def checked(name)
    define_method("#{name}=") do |v|
      raise Bad, "#{name} over #{LIMIT}" if v > LIMIT
      @v = v
    end
  end
end
class Chk; extend Limits; checked :x; attr_reader :v; end
a = Chk.new
a.x = 2
p a.v
begin
  a.x = 9
rescue Limits::Bad => e
  p e.class, e.message
end

# a base class's, in the class below it
class Joins
  SEP = "-"
  def self.joined(name) = define_method("j_#{name}") { |*a| a.join(SEP) }
end
class Low < Joins; joined :x; end
p Low.new.j_x(1, 2)

# the block's own scopes: a nested block, a default, a constant path, defined?, a rescue class, an interpolation
module Outer
  ROOT = "r"
  module Codes
    OK = 200
    LIST = %w[x y]
  end
  class Oops < StandardError; end
  module Macros
    def m(name)
      define_method("m_#{name}") do |k = ROOT, *rest|
        begin
          raise Oops, "bad" if rest.include?(:bad)
          Codes::LIST.map { |e| "#{e}#{ROOT}#{Codes::OK}#{k}" } + [defined?(ROOT), Codes.name]
        rescue Oops => e
          [e.class, e.message]
        end
      end
    end
  end
end
class Deep; extend Outer::Macros; m :a; end
class Deeper; extend Outer::Macros; m :b; end
p Deep.new.m_a, Deeper.new.m_b("k"), Deep.new.m_a(1, :bad)

# singleton-side and instance_exec uses
class Base
  KINDS = { a: 1 }
  class << self
    def m(*names)
      names.each do |n|
        define_method("k_#{n}") { KINDS.fetch(n, 0) }
        define_singleton_method("s_#{n}") { KINDS.key?(n) }
      end
    end
  end
end
class Side < Base; m :a, :b; end
p Side.new.k_a, Side.new.k_b, Side.s_a, Side.s_b

# the exception class of a clause of the block itself
module Ext
  class MyErr < StandardError; end

  def guarded(name)
    define_method("#{name}_g") do
      raise MyErr, "m"
    rescue MyErr => e
      [e.class.name, name]
    end
  end
end

class Bar
  extend Ext
  guarded :b
end
p Bar.new.b_g
