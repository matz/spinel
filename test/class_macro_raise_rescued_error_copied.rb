# A class-body macro whose check raises, with the error rescued around the
# class: the rescue clause copies the error to another local and back. The
# method after the raise is not made.
module Macros
  def checked(name, type)
    check(type)
    define_method(name) { type }
  end

  def check(type)
    raise TypeError, "no type #{type.inspect}" unless type == :string
  end

  def plain(name, type)
    raise TypeError, "plain #{type.inspect}" unless type == :string
    define_method(name) { type }
  end
end

class Base
  extend Macros
end

begin
  class Other < Base
    checked :name, :string
    checked :size, :float
  end
rescue TypeError => e
  t = e
  e = t
  puts e.message
end
p Other.new.name, Other.instance_methods(false)
p Other.method_defined?(:size)

begin
  class Third < Base
    plain :kind, :string
    plain :width, :float
  end
rescue TypeError => e2
  e2 = e2
  puts e2.message
end
p Third.instance_methods(false)

begin
  class Fourth < Base
    checked :label, :string
    checked :depth, :int
  end
rescue TypeError => e3
  copy = e3
  puts copy.message
end
p Fourth.instance_methods(false)

# (a rescue clause that runs code of its own: the check's raise still ends the
# macro, and the method after it is not made)
begin
  class Fifth < Base
    checked :title, :string
    checked :weight, :float
  end
rescue TypeError => e4
  copy = e4
  first = [1].first
  puts e4.message, first
end
p Fifth.instance_methods(false), Fifth.method_defined?(:weight)
p((Fifth.new.weight rescue :none))
