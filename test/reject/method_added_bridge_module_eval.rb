# Added travels into a module no `module` statement names: the hook may run
# for any class.
module Added
  def method_added(name) = puts("added #{name}")
end

Bridge = Module.new
Bridge.include Added

class K
  extend Bridge
  class_eval "def one = 1"
end

p K.new.one
