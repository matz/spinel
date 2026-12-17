class Project
  def initialize = @n = 0
  def deconstruct
    @n += 1
    block_given? ? yield : [@n]
  end
end
obj = Project.new
case obj
in [v] => whole
  p v, whole.equal?(obj)
end
