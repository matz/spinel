class Base
  def self.helpers(&block)
    class_eval(&block) if block
  end
end
class App < Base
  n = 5
  helpers do
    p n
    def b = 2
  end
end
p App.new.b
