# A class macro that redefines the instance method of its own name, given an
# argument that is not a literal, in a program that gives an object a
# singleton method.
note = Object.new
def note.text = "a note"

class Base
  def self.options(opts)
    define_method(:options) { super().merge(opts) }
  end

  def options = { level: 0 }
end

class First < Base
  options owner: self
end

class Second < First
  options level: 2, kind: Comparable
end

p note.text
p First.new.options, Second.new.options, Base.new.options
