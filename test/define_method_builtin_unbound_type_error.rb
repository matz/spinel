# define_method of a builtin class's UnboundMethod in a class of the
# program not under that class raises TypeError, as CRuby's does, and
# defines nothing.
class Base
  def x = 1
end
class Pt < Base
  begin
    define_method(:sz, String.instance_method(:size))
  rescue TypeError => e
    p e.message
  end
  define_method(:len, Array.instance_method(:length)) rescue p $!.class
end
class Plain
  begin
    define_method(:f, Integer.instance_method(:succ))
  rescue TypeError => e
    p e.message
  end
end
p Pt.new.respond_to?(:sz), Pt.new.respond_to?(:len), Plain.new.respond_to?(:f)
p Pt.new.x + (ARGV.size > 3 ? 1 : 0)
