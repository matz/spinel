# A class-body macro whose call raises: the statements ahead of the raise run
# where the call stands, then the raise does, and what the macro and the
# class body hold after it does not run.
module Macros
  def many(name, dependent: nil)
    mode = nil
    unless dependent.nil?
      mode = dependent.to_s
      raise ArgumentError, "unknown dependent: #{dependent}" unless mode == "destroy" || mode == "delete_all"
    end
    define_method(name) { "#{name} (#{mode.inspect})" }
  end

  def checked(name, type)
    check(type)
    define_method(name) { type }
  end

  def check(type)
    raise TypeError, "no type #{type.inspect}" unless type == :string
  end
end

class Base
  extend Macros
end

# (methods of other classes with the names that a rescue uses)
class Note
  def message = "note"
  def ===(other) = false
  class << Note
    def make = new
  end
end

begin
  class Thing < Base
    many :tags
    many :parts, dependent: :nullify
    AFTER = 2
  end
  message = "accepted"
rescue ArgumentError => e
  message = e.message
end
puts message
p Thing.new.tags, Thing.instance_methods(false)
p Thing.const_defined?(:AFTER)

begin
  class Other < Base
    checked :name, :string
    checked :size, :float
  end
rescue TypeError => e
  puts e.message
end
p Other.new.name, Other.instance_methods(false)

class Fine < Base
  many :parts, dependent: :destroy
end
p Fine.new.parts

# (in a block that builds a class, the check is left as a call)
begin
  Unnamed = Class.new(Base) { checked :size, :float }
rescue TypeError => e
  puts e.message
end
