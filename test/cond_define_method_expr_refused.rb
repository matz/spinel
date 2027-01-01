# a define_method whose value is read raises NotImplementedError on a frozen class, and defines the method on one
# that is not frozen yet
class Late
  VAL = define_method(:tick) { 9 }
  freeze
end
p Late::VAL, Late.new.tick

class Shut
  freeze
  begin
    p(true && define_method(:tick) { 1 })
  rescue FrozenError, NotImplementedError
    p :refused
  end
  begin
    p(true && private(attr_reader(:tock)))
  rescue FrozenError, NotImplementedError
    p :refused
  end
end

class Sent
  send(:freeze)
  begin
    p(true && define_method(:tick) { 1 })
  rescue FrozenError, NotImplementedError
    p :refused
  end
end
