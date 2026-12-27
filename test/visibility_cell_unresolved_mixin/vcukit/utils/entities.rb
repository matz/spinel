module VcuKit
  module Utils
    module Entities
      def entity(point_or_name)
        "&#{point_or_name};"
      end
      module_function :entity
    end
  end
end
