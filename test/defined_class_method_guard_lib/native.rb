module Scan
  module Native
    def self.scan(x) = [x, :native]
    def self.gone(x) = x
    def self.hidden(x) = x
    private_class_method :hidden
    class << self
      undef_method :gone
    end
  end
end
