require 'vcukit/parser/html'
module VcuKit
  module Parser
    class VcuKit
      def parse_html_entity
        begin
        rescue ::VcuKit::Error
          @tree.children << Element.new(:entity, ::VcuKit::Utils::Entities.entity('amp'),
                                        nil, location: start_line_number)
        end
      end
    end
  end
end
