module M
  def self.setup = (def mm = :m)
end
p M.method_defined?(:mm)
p M.public_method_defined?(:mm)
p M.instance_methods(false).include?(:mm)
M.setup
p M.method_defined?(:mm)
