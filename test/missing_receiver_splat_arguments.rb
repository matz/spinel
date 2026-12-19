class Receiver
  def initialize
    p :receiver
  end
end

class Arguments
  def to_a
    p :array
    [1, 2]
  end

  def to_hash
    p :hash
    {key: 3}
  end
end

args = Arguments.new
begin
  Receiver.new.unknown(*args, **args)
rescue NoMethodError => error
  p error.receiver.class, error.name, error.args
end

begin
  Receiver.new.unknown(*args, **{}, &nil)
rescue NoMethodError => error
  p error.args
end

begin
  Receiver.new.unknown('a"b': p(4), "a\0b": 5)
rescue NoMethodError => error
  p error.args
end

begin
  Receiver.new.unknown(*args, **raise("stop"))
rescue => error
  p error.message
end
