# autoload.rb -- the rule of an `autoload` of a path of the run.
#
# spinel resolves an autoload whose path it knows when it compiles, and
# the file is then a file of the program. It compiles any other autoload
# too:
#
#   %w[WORDS NAMES].each { |name| autoload name, File.join(dir, name.downcase) }
#
# The binary then fails at a read of such a constant: native code runs no
# Ruby file. spinel does not refuse the line, so no refusal names it. The
# build finds each such line in the files of the gems (gems.rb), and the
# choice starts with them (select.rb).
#
# The rule gives the call to the interpreter (eval_with.rb):
#
#   autoload name, File.join(dir, name.downcase)
#     ->
#   ::Fluxpinel.eval_with(self, "Scope", "autoload name, ...", ["name", "dir"], [name, dir], PATH, LINE)
#
# The interpreter has the autoload, and it loads the file at the first
# read of the constant in the code that it runs. The constant is one of
# the interpreter alone. The compiled part reads it through the
# interpreter (undefined.rb).
#
# The rule leaves an autoload whose path is a string literal: spinel
# resolves it, or the line fails with the interpreter too.
#
# A class of the program with such a constant as its superclass is a
# limit. spinel compiles the class with no warning, and its binary raises
# NameError at the class. The choice ends for a program with such a
# class, when the text of the autoload tells the name (select.rb). A name
# that the program makes when it runs is not known here.

require_relative "../eval_with"

module Fluxpinel
  module Xpin
    module Select
      module Rules
        class Autoload
          TARGET = %w[CallNode autoload].freeze

          # no refusal of spinel is of the kind of the rule
          def takes?(_refusal) = false

          def target(_refusal) = TARGET

          # the path of the autoload is a string literal
          def self.literal?(node)
            args = node.arguments&.arguments || []
            args.size == 2 && args[1].is_a?(Prism::StringNode)
          end

          # the name of the constant of the autoload, when the text of
          # the call tells it (a Symbol or a String), or nil
          def self.name_of(node)
            first = (node.arguments&.arguments || []).first
            first.is_a?(Prism::SymbolNode) || first.is_a?(Prism::StringNode) ? first.unescaped : nil
          end

          def rewrite(node, place)
            return nil if self.class.literal?(node)
            EvalWith.edit(node, place, "autoload", nil)
          end
        end
      end
    end
  end
end
