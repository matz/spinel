# Module.nesting in a Module.new block a class method's `class << self`
# prepends: the module is not named, and the prepend stays refused
module Registry
  def self.register(x) = "register #{x}"

  def self.lock!
    class << self
      prepend(Module.new do
        def register(x) = "locked #{x} #{Module.nesting.inspect}"
      end)
    end
  end
end

Registry.lock!
puts Registry.register(2)
