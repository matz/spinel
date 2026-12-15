module Outer
  module Inner
    class User
      def run = Target.reason(503)
      def kind = Target.new.kind
    end
    class Target
      def self.reason(status) = "status #{status}"
      def kind = "inner"
    end
  end
end
