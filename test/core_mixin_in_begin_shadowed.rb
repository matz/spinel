# a constant of the name that is no module: the include raises, and the alias behind it is not made
class Shadowed
  Comparable = 1
  def foo = 1
  begin
    include Comparable
    alias_method :bar, :foo
  rescue TypeError => e
    puts e.class
  end
end
p Shadowed.method_defined?(:bar), Shadowed.new.respond_to?(:bar)

module Outer
  Enumerable = "x"
  class Inner
    def foo = 1
    begin
      include Enumerable
      alias_method :bar, :foo
    rescue TypeError => e
      puts e.class
    end
  end
end
p Outer::Inner.method_defined?(:bar)

# one written by its path
class ByPath; end
ByPath::Comparable = 1
class ByPath
  def foo = 1
  begin
    include Comparable
    alias_method :bar, :foo
  rescue TypeError => e
    puts e.class
  end
end
p ByPath.method_defined?(:bar)
