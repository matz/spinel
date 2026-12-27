module AmnLib
  module P
    PEER = $peers ? Q : nil
    def self.peer = Q.name
  end
end
($order ||= []) << "p"
