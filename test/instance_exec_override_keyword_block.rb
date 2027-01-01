# An override that yields, and a block with keyword parameters
class Float
  def instance_exec(*r, &) = yield(*r)
end
p 1.5.instance_exec(1) { |x, k: 4| [x, k] }
p 1.5.instance_exec(1) { |x, **o| [x, o] }
