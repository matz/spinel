# A visibility word a class method runs over an inherited method, where the
# class is written inside its superclass's body, and where a class between
# the two is reopened with a word of its own.
class Outer
  private
  def a = 1
  class Inner < Outer
    def self.open! = public(:a)
  end
end
p Outer::Inner.new.respond_to?(:a)
Outer::Inner.open!
p Outer::Inner.new.respond_to?(:a)

class Base
  private
  def b = 7
end
class Mid < Base
end
class Under < Mid
  def self.open! = public(:b)
end
class Mid; public :b; end
p Under.new.b
Under.open!
p Under.new.b
