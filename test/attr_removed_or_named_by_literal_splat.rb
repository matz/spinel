# An accessor a remove_method takes away, in the class or in a module the
# class includes, raises NoMethodError where it is called after; names a
# splat of an Array literal gives a removal, a visibility word or an attr_*
# are the names written out.
module Taken
  attr_accessor :mark
  remove_method(*%w[mark=])
end
class Took < StandardError
  include Taken
end
begin
  raise Took
rescue Took => e
  begin
    e.mark = 1
  rescue NoMethodError
    p :no_writer
  end
  p e.instance_variable_get(:@mark)
end

class Plain
  attr_accessor :a, :b
  remove_method :a
  remove_method(*[:b=])
end
o = Plain.new
begin
  p o.a
rescue NoMethodError
  p :no_reader
end
begin
  o.b = 2
rescue NoMethodError
  p :no_writer
end
p o.b

class Hidden
  attr_accessor :x
  private(*%i[x=])
  def set(v) = (self.x = v)
end
h = Hidden.new
begin
  h.x = 3
rescue NoMethodError
  p :private_writer
end
h.set(4)
p h.x

class Listed
  attr_accessor(*%i[m n])
end
l = Listed.new
l.m = 5
l.n = 6
p [l.m, l.n]
