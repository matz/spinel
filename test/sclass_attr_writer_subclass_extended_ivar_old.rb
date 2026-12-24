module Consts
  def kind(k = nil) = k.nil? ? @k : (@k = k)
end
class E
  extend Consts
  class << self; attr_writer :k; end
  kind :box
end
class F < E
  self.k = :f
  p kind
end
