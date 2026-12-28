class A1
  module Reqs
    def self.included(base) = base.extend(CM)
    module CM
      def cm = [name, :cm]
    end
  end
end
