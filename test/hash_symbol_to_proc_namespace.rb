module Namespace
  class Symbol
  end
  def self.go(h) = h[:x].to_proc.call("q")
end
p Namespace.go({x: :upcase})
