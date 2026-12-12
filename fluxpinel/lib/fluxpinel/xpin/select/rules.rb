# rules.rb -- the rules of the rewrite: one for each kind of place that
# the interpreter runs.
#
# A rule answers two questions:
#
#   takes?(refusal)        the refusal is one of the kind of the rule
#   rewrite(node, source)  what to do with a node of such a refusal: an
#                          Edit, or a Skip with the reason (edit.rb). nil
#                          for a node that cannot be the node of the
#                          refusal: the line of a refusal can have other
#                          nodes of the same kind and name
#
# A refusal names a line and no column. When two nodes of its line can be
# the refused node, the rewrite of the wrong one changes what the program
# does, so no rule gets such a line (select.rb).
#
# A rule reads the node and the text of its file, and nothing else: it
# knows no other rule and no step of the build. A new kind of place is a
# new file in rules/ and a new row of ALL.

require_relative "edit"
require_relative "rules/load"

module Fluxpinel
  module Xpin
    module Select
      module Rules
        ALL = [Load.new].freeze

        # the rule of a refusal, or nil
        def self.for(refusal)
          ALL.find { |rule| rule.takes?(refusal) }
        end
      end
    end
  end
end
