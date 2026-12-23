module M
  def self.setup = (def mm = :m)
end
class K; include M; end
p M.instance_methods(false).include?(:mm)
p M.method_defined?(:mm)
p M.public_method_defined?(:mm)
p K.method_defined?(:mm)
p K.new.respond_to?(:mm)
M.setup
p M.instance_methods(false).include?(:mm)
p M.method_defined?(:mm)
