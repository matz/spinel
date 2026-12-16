# The class-body macro form declines: a class_eval of a String in the
# program may write a constant the guard reads, under a name the source
# does not spell, and the walk grafts such a text where it can.
RESERVED = %w[@type @id].freeze

class Reopener
  def reopen(mod, code) = mod.class_eval(code)
end

class Base
  def self.param(name)
    attr_accessor(name) unless RESERVED.include?(name.to_s)
  end
end

class C < Base
  param :path
end

c = C.new
c.path = "/tmp"
p c.path
