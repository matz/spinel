# rules.rb -- the rules of the rewrite: one for each kind of place that
# the interpreter runs.
#
# A rule answers three questions:
#
#   takes?(refusal)       the refusal is one of the kind of the rule
#   target(refusal)       the kind and the name of the node of such a
#                         refusal, for Prism (locate.rb)
#   rewrite(node, place)  what to do with a node of such a refusal: an
#                         Edit, or a Skip with the reason (edit.rb). nil
#                         for a node that cannot be the node of the
#                         refusal: the line of a refusal can have other
#                         nodes of the same kind and name
#
# A rule can answer one more question:
#
#   also(node, place)     the other nodes that change with the node of a
#                         refusal: an Edit or a Skip for each, with its
#                         line. A Skip here leaves its node and does not
#                         end the choice: the reason goes to the note of
#                         the place
#
# A refusal names a line and no column. When two nodes of its line can be
# the refused node, the rewrite of the wrong one changes what the program
# does, so no rule gets such a line (select.rb).
#
# A rule reads the node and the file of the node (Place), and nothing
# else: it knows no other rule and no step of the build. A new kind of
# place is a new file in rules/ and a new row of ALL.
#
# spinel compiles an autoload of a path of the run, and the binary fails
# there. The rule of such a line (rules/autoload.rb) thus has no refusal,
# and it is no row of ALL.

require_relative "edit"

module Fluxpinel
  module Xpin
    module Select
      module Rules
        # The file of a node. source: the text of the file. locate: its
        # parse (locate.rb). path: the Ruby text that gives the path of
        # the file in the program, as `__FILE__` gives it in the file of
        # the user.
        Place = Struct.new(:source, :locate, :path) do
          # the text of a node
          def text(node) = source.byteslice(node.location.start_offset...node.location.end_offset)
        end
      end
    end
  end
end

require_relative "rules/load"
require_relative "rules/define_method"
require_relative "rules/singleton_class"
require_relative "rules/mixin"
require_relative "rules/autoload"
require_relative "rules/erb_binding"

module Fluxpinel
  module Xpin
    module Select
      module Rules
        ALL = [Load.new, DefineMethod.new, SingletonClass.new, Mixin.new, ErbBinding.new].freeze
        # the rule of a place that spinel does not refuse: the build names
        # the lines of such a place (select.rb)
        AUTOLOAD = Autoload.new

        # the rule of a refusal, or nil
        def self.for(refusal)
          ALL.find { |rule| rule.takes?(refusal) }
        end
      end
    end
  end
end
