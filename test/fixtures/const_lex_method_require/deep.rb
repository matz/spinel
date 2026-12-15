module Outer
  module Inner
    module Deep
      class User
        def run = "#{Target.reason(7)} #{Target.new.kind}"
      end
      class Target
        def self.reason(status) = "deep #{status}"
        def kind = "deep"
      end
    end
  end
end
