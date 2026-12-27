module VcuKit
  module Parser
    class VcuKit < Base
      def parse
        parse_blocks(@root, adapt_source(source))
      end
      def parse_blocks(el, text = nil)
        status = catch(:stop_block_parsing) do
          until @src.eos?
            @block_parsers.any? do |name|
              if @src.check(@parsers[name].start_re)
                send(@parsers[name].method)
              else
              end
            end || begin
            end
          end
        end
      end
      require 'vcukit/parser/vcukit/html_entity'
    end
  end
end
