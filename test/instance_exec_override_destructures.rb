# An override whose parameters take an argument apart leaves the call with the builtin
class Integer
  def instance_exec((a, c), &b) = super
end
p 3.instance_exec([1, 2]) { |x| x }
