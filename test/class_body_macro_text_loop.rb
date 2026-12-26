# A class-body macro's loop over its names, an Array the loop fills, and the
# file and line of the call a text takes.
class Module
  def constants_as(*names, location: nil)
    location ||= caller_locations(1, 1).first
    text = []
    names.each_with_index { |n, i| text << "def #{n} = #{i}" << "def #{n}_at = __LINE__" }
    class_eval(text.join(";"), location.path, location.lineno)
  end

  def pairs(*names)
    names.each { |a| %w[x y].each { |b| class_eval("def #{a}#{b} = :#{a}#{b}") } }
  end

  def joined(name)
    text = +""
    text << "def #{name}" << " = 1"
    class_eval(text)
  end

  def until_stop(*names)
    names.each do |n|
      return if n == :stop
      class_eval("def #{n} = :#{n}")
    end
    class_eval("def finished = true")
  end

  def shared(name, value)
    class_variable_set("@@#{name}", value)
    class_variable_set("@@#{name}_too", value)
    class_eval("def self.#{name} = [@@#{name}, @@#{name}.equal?(@@#{name}_too)]")
  end
end

class C
  constants_as :a, :b

  constants_as :c
  pairs :p, :q
  joined :j
  until_stop :r, :stop, :s
  shared :o, Array.new(2) { |i| i }
end

c = C.new
p c.a, c.b, c.a_at, c.b_at, c.c, c.c_at
p c.px, c.qy, c.j, c.r
p c.respond_to?(:s), c.respond_to?(:finished)
p C.o
