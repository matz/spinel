module Outer
  module Inner
    class User
      def run = Target.name
    end
    Target = Class.new if ENV["SPINEL_NO_SUCH_VAR"]
  end
end
