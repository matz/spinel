# `::Module = Factory` gives the name to a class of the program, whose `new`
# hands the block to class_eval: the def is the App's, not a new module's.
class Base
  def self.helpers(&b)
    class_eval(&b)
  end
end

class App < Base; end

class Factory
  def self.new(&b) = App.helpers(&b)
end

::Module = Factory
Module.new do
  def hi = "hi"
end
p App.new.hi
