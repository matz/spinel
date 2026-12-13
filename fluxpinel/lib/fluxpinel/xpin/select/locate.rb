# locate.rb -- the nodes of a file that a refusal of spinel names.
#
# A refusal has the line of the place, and its rule tells the kind of the
# node and the name of the node (rules.rb). The number of the node is the
# one of spinel, so Prism finds the node again: each node of that kind
# and name that starts on the line. A line with two such nodes gives the
# two, and the caller decides what such a line means (select.rb).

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

        # The nodes of a kind and a name that start on a line, in the
        # order of the file. No kind gives no node, and no name gives the
        # nodes of each name.
        def nodes(line, kind, name)
          return [] if kind.nil?
          found = []
          walk(root) do |node|
            next unless node.location.start_line == line
            next unless node.class.name == "Prism::#{kind}"
            next unless name.nil? || (node.respond_to?(:name) && node.name.to_s == name)
            found << node
          end
          found
        end

        # the nodes from the root down to node, node last
        def path(node, from = root, above = [])
          here = above + [from]
          return here if from.equal?(node)
          from.compact_child_nodes.each do |child|
            found = path(node, child, here)
            return found if found
          end
          nil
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
