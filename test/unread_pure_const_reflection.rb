# Constant reflection (const_get, const_defined?, constants) must observe
# otherwise-unread pure constants (#10592).
class Reflected
  ARR = [1, 2, 3]
  MAP = { "a" => "b" }.freeze
end

p Reflected.constants.sort
p Reflected.const_defined?(:ARR)
p Reflected.const_get(:ARR)
p Reflected.const_get(:MAP)["a"]
