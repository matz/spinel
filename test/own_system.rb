def system(*a, **o) = "own system"
p system("true", out: File::NULL)
class Object
  def system(*a, **o) = "own obj system"
end
p self.system("true", err: File::NULL)
module Kernel
  def detect = 1
end
