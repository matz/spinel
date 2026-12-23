class HookBase
  def self.class_eval(s)
    puts "own class_eval"
  end
end
K = Class.new(HookBase)
class K
  class_eval "def x = 1"
end
p K.new.respond_to?(:x)
