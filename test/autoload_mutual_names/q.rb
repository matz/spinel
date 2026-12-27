module AmnLib
  module Q
    PEER = $peers ? P : nil
    def self.peer = P.name
  end
end
($order ||= []) << "q"
