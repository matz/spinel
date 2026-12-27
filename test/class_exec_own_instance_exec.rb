# A program's own instance_exec, here by alias, is not what class_exec runs.
class C
  def self.zz(*a) = :own
  class << self
    alias instance_exec zz
  end
end
p C.class_exec(4) { |x, y = nil| x }
p C.instance_exec(4)
