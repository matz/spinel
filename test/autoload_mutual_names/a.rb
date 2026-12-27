module AmnLib
  class A
    LATE = -> { B }
    PEER = $peers ? B : nil
    def self.peer = B.name
  end
end
