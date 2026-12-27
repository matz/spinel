module VcuKit
  module Parser
    class Html < Base
      class ElementConverter
        include Constants
        include ::VcuKit::Utils::Entities
        def self.convert(root, el = root)
          new(root).process(el)
        end
      end
    end
  end
end
