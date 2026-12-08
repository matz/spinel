# spinel: reject-subclass: Object#extend is not supported by AOT compilation
# A module whose accessor has remove_method history must not be admitted as a
# body extend that materializes and copies the removed reader.
module M
  attr_reader :x
  remove_method :x
end

class C
  def self.activate
    extend M
    nil
  end
end

C.activate
p C.x
