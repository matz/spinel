module Outer
  module Inner
    class User < Runner::Suite
      def run
        puts Target.reason(503)
        puts Target.new.kind
        puts Inner.load_deep.run
      end
    end
    class Target
      def self.reason(status) = "status #{status}"
      def kind = "inner"
    end
    def self.load_deep
      require_relative "deep"
      Deep::User.new
    end
  end
end
