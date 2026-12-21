# The argument changes the definition before module_function copies it.
module Source
  def original = 1

  def self.snapshot(_arg)
    module_function :original
    nil
  end
end

Source.snapshot(module Source
  def original = 2
end)
p Source.original
