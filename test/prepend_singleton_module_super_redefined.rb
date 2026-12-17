# A module prepended to a module's singleton class calls the class method it
# prepends to with super, and a later reopening redefines that method: the
# calls before it reach the first definition, and the ones after it the new.
module Hook
  def greet
    "hook " + super
  end
end

module Tool
  def self.greet = "base"
end

Tool.singleton_class.prepend(Hook)
puts Tool.greet

module Tool
  def self.greet = "redefined"
end
puts Tool.greet
