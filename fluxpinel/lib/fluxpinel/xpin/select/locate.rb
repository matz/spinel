# locate.rb -- the nodes of a file that a refusal of spinel names.
#
# A refusal has the line of the place, the kind of its node and the name
# of the node (refusals.rb). The number of the node is the one of spinel,
# so Prism finds the node again: each node of that kind and name that
# starts on the line. A line with two such nodes gives the two. A rewrite
# of a node that spinel compiles gives the same result, and only runs
# slower.

require "prism"

module Fluxpinel
  module Xpin
    module Select
      class Locate
        # source: the text of the file
        def initialize(source)
          @result = Prism.parse(source)
        end

        # the file parses
        def ok? = @result.errors.empty?

        # the root of the file
        def root = @result.value

        # The nodes of the refusal, in the order of the file. A refusal
        # with no kind has no node here.
        def nodes(refusal)
          return [] if refusal.kind.nil?
          found = []
          walk(root) do |node|
            next unless node.location.start_line == refusal.line
            next unless node.class.name == "Prism::#{refusal.kind}"
            next unless refusal.name.nil? || (node.respond_to?(:name) && node.name.to_s == refusal.name)
            found << node
          end
          found
        end

        # each node below node, node first
        def walk(node, &block)
          block.call(node)
          node.compact_child_nodes.each { |child| walk(child, &block) }
        end
      end
    end
  end
end
