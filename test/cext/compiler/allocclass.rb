require_relative "allocclass"
class AllocExample
  def initialize
    raise "unexpected initialization"
  end
end

p AllocClass.make(AllocExample).class
p AllocClass.make(Object).class
[Kernel, AllocClass, 5, nil, "Object"].each do |value|
  begin
    p AllocClass.make(value)
  rescue TypeError => error
    p error.message
  end
end
