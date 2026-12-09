class Finished
  attr_reader :flag
  def initialize = @flag = false
  def finish(value) = @flag = true
end

class Initialized
  attr_reader :flag
  def initialize(value) = @flag = true
end

class SetValue
  attr_reader :flag
  def initialize = @flag = true
end

class BadName
  attr_reader :flag
  def initialize = @flag = true
end

begin
  a = Finished.allocate
  a.finish((raise "argument"; 1))
rescue RuntimeError
  p a.flag
end

begin
  b = Initialized.allocate
  b.send(:initialize, (raise "argument"; 1))
rescue RuntimeError
  p b.flag
end

begin
  c = SetValue.allocate
  c.instance_variable_set(:@flag, (raise "value"; true))
rescue RuntimeError
  p c.flag
end

begin
  d = BadName.allocate
  d.instance_variable_set(:bad, 1)
  d.instance_variable_set(:@flag, true)
rescue NameError
  p d.flag
end
