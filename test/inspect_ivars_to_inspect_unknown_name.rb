class H
  def initialize; @a = 1; @b = 2; end
  def instance_variables_to_inspect = [:@zz, :@b]
end
class I
  def initialize; @a = 1; @b = 2; end
  def instance_variables_to_inspect = ["@b"]
end
puts H.new.inspect.sub(/0x\h+/, "")
puts I.new.inspect.sub(/0x\h+/, "")
