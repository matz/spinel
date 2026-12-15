# edit.rb -- a change of the text of a file, and the reason for no change.
#
# An Edit replaces the bytes of a node with a text. The text has as many
# lines as the node, so each line of the file keeps its number: a message
# of spinel and a backtrace of the binary name the lines of the file of
# the user.

module Fluxpinel
  module Xpin
    module Select
      # from, to: the bytes of the file that text replaces. what: the
      # name of the place for the user ("load"), or nil for an edit that
      # gives no place to the interpreter. note: what the user must know
      # of the place, or nil.
      Edit = Struct.new(:from, :to, :text, :what, :note)
      # reason: why a rule leaves a node as it is
      Skip = Struct.new(:reason)

      module Edits
        # The text with the edits, and the edits that went in. An edit
        # inside another one stays out: the text of the outer one has the
        # node of the inner one again, for the next round.
        def self.apply(text, edits)
          kept = []
          edits.sort_by { |e| [e.from, -e.to] }.each do |e|
            kept << e if kept.empty? || e.from >= kept.last.to
          end
          out = text.b
          kept.reverse_each do |e|
            old = out.byteslice(e.from...e.to)
            raise ArgumentError, "an edit changes the lines of a file" if old.count("\n") != e.text.count("\n")
            out = out.byteslice(0, e.from) + e.text.b + out.byteslice(e.to..)
          end
          [out, kept]
        end
      end
    end
  end
end
