# A `new` defined in `class << Module` takes the builtin's place, inside an
# unrelated class too, and hands the block to class_eval.
class Base
  def self.helpers(&b)
    class_eval(&b)
  end
end

class App < Base; end

class Other
  class << Module
    def new(&b) = App.helpers(&b)
  end
end

Module.new do
  def hi = "hi"
end
p App.new.hi
