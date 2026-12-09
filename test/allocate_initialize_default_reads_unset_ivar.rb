class Flag
  def initialize(previous = @flag)
    @flag = true
    p previous
  end
end

class Child < Flag
end

Child.new(false)
flag = Flag.allocate
flag.__send__(:initialize)
puts :done
