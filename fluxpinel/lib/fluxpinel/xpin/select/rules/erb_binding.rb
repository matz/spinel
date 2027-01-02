# erb_binding.rb -- the rule of `ERB.new(...).result(binding)`.
#
# spinel compiles a `binding` to a raise, and tells it:
#
#   warning: binding is not supported (raises NotImplementedError when reached)
#
# The rule takes a `binding` that is the argument of `result` or `run` of
# an ERB that the same expression makes. The compiled part makes the Ruby
# source of the template (`ERB#src` of the erb package of spinel, which
# `erb/compiler` has), and the interpreter runs one eval of that source:
#
#   ERB.new(t).result(binding)
#     ->
#   (require "erb/compiler"; ::Fluxpinel.eval_with(self, "Scope",
#     "::Kernel.eval(__fx_src, binding, \"(erb)\", 0)", ["__fx_src", "a"],
#     [ERB.new(t).src, a], PATH, LINE))
#
# `run` prints that result and answers nil. A new ERB has no filename and
# the line 0, so the text has the two as CRuby's `result` gives them.
#
# The template is a String of the run, so the build does not know the
# names in it. The eval gets each local of the place: the locals of the
# def (or the class body, or the program) and of the blocks around the
# place. A local that the place writes only after the call is nil there,
# as in a binding of CRuby. The interpreter has the locals as copies.
#
# The template has the block of the method of the place, as a layout
# with `<%= yield %>` needs it. In a def, the call is
# `::Fluxpinel.eval_with_block(..., LINE, BLOCK)`: BLOCK is a Proc that
# yields, or nil with no block (the constant BLOCK below).
#
# The rule leaves:
#
# - a `binding` in any other place (a local, another call, a receiver
#   that is no `ERB.new(...)` of the expression)
# - an ERB.new with more than the template, `trim_mode: nil` or
#   `trim_mode: "-"`, and `eoutvar:`: the package has no other mode, and
#   the interpreter alone runs such a program
# - a local that is a Method of the compiled part, a local that has the
#   name of a reserved word or of a parameter with no name of a block,
#   and a local that a loop or a block around the call writes after it
# - a call with a block, or on more than one line
#
# NOTE tells the user what the template does not have (docs/design.md,
# section 3.3.22).

require_relative "../eval_with"

module Fluxpinel
  module Xpin
    module Select
      module Rules
        class ErbBinding
          WHYS = ["binding is not supported", "Kernel#binding is not supported"].freeze
          WHAT = "template of the ERB"
          NOTE = "the template has copies of the locals, and does not see the name of the method, " \
                 "the global variables and the class variables of the program, and before the first load of a file " \
                 "not its private methods; it writes an instance variable only with a value that fits the field"
          SRC = "__fx_src"
          # `eval` and `print` of Kernel, as in ERB: the self of the
          # place can have a method of the name
          TEXT = "::Kernel.eval(#{SRC}, binding, \"(erb)\", 0)".freeze
          # The block of the def as a Proc. A local of a `&name` is not
          # always that block: the def can write it, and a parameter of a
          # block can hide it.
          BLOCK = "(block_given? ? proc { |*__fx_a, **__fx_k| yield(*__fx_a, **__fx_k) } : nil)"
          RESERVED = %w[
            BEGIN END __ENCODING__ __FILE__ __LINE__ alias and begin break case class def defined? do else elsif
            end ensure false for if in module next nil not or redo rescue retry return self super then true undef
            unless until when while yield
          ].freeze
          # a local that a text can name: not `*`, `**`, `&` or `...`
          NAME = /\A[a-z_[^\x00-\x7F]][A-Za-z0-9_[^\x00-\x7F]]*\z/
          PARAMETERS = [Prism::RequiredParameterNode, Prism::OptionalParameterNode, Prism::RestParameterNode,
                        Prism::RequiredKeywordParameterNode, Prism::OptionalKeywordParameterNode,
                        Prism::KeywordRestParameterNode, Prism::BlockParameterNode].freeze
          NUMBERED = /\A_[1-9]\z/
          # a node that has locals of its own, on the way down to a place
          HOLDERS = [Prism::ProgramNode, Prism::DefNode, Prism::ClassNode, Prism::ModuleNode, Prism::BlockNode,
                     Prism::LambdaNode].freeze

          def takes?(refusal) = refusal.kind.nil? && WHYS.include?(refusal.why)

          def target(_refusal) = %w[CallNode binding]

          def rewrite(node, place)
            # `x.binding` is a method of the program, and not the node of
            # the refusal
            return nil unless node.receiver.nil?
            return Skip.new("a binding with an argument") if node.arguments || node.block
            path = place.locate.path(node)
            call = path[-3]
            unless path[-2].is_a?(Prism::ArgumentsNode) && call.is_a?(Prism::CallNode) &&
                   %i[result run].include?(call.name) && path[-2].arguments.size == 1
              return Skip.new("a binding that is not the one argument of `ERB.new(...).result` or `run`")
            end
            return Skip.new("a #{call.name} of an ERB with a block") if call.block
            # a parameter after that one is no local yet at the place
            if path.any? { |n| n.is_a?(Prism::ParametersNode) }
              return Skip.new("a #{call.name} of an ERB in the default value of a parameter")
            end
            at = call.location
            return Skip.new("a #{call.name} of an ERB on more than one line") unless at.start_line == at.end_line
            made = call.receiver
            why = not_new(made)
            return Skip.new("a #{call.name} whose receiver is #{why}") if why
            names, values = locals(path, call)
            return names if names.is_a?(Skip)
            text = EvalWith.call(call, place, TEXT, [SRC, *names], ["#{place.text(made)}.src", *values], WHAT,
                                 block_of(path))
            return text if text.is_a?(Skip)
            text = "(require \"erb/compiler\"; #{text})"
            text = "(::Kernel.print(#{text}); nil)" if call.name == :run
            Edit.new(at.start_offset, at.end_offset, text, WHAT, NOTE)
          end

          private

          # The Ruby text of the block of the method of the place, as a
          # Proc or nil: a `yield` of the template calls it. nil when the
          # place is in no def, where there is no block. path: the nodes
          # from the root down to the `binding`.
          def block_of(path)
            home = path.rindex { |n| EvalWith::SCOPES.include?(n.class) }
            method = home ? path[home] : nil
            method.is_a?(Prism::DefNode) ? BLOCK : nil
          end

          # Why the node is no `ERB.new` that the package compiles as
          # the interpreter does, or nil.
          def not_new(node)
            return "no `ERB.new(...)` of the expression" unless node.is_a?(Prism::CallNode) && node.name == :new && erb?(node.receiver)
            return "an ERB.new with a block" if node.block
            args = node.arguments ? node.arguments.arguments : []
            keys = args.last.is_a?(Prism::KeywordHashNode) ? args.last : nil
            plain = keys ? args[0...-1] : args
            unless plain.size == 1 && !plain.first.is_a?(Prism::SplatNode) && !plain.first.is_a?(Prism::ForwardingArgumentsNode)
              return "an ERB.new with arguments that are not one template and keywords"
            end
            (keys ? keys.elements : []).each do |pair|
              key = pair.is_a?(Prism::AssocNode) && pair.key.is_a?(Prism::SymbolNode) ? pair.key.unescaped : nil
              return "an ERB.new with keywords that the text of the file does not show" if key.nil?
              next if key == "eoutvar"
              return "an ERB.new with the keyword #{key}" unless key == "trim_mode"
              mode = pair.value
              next if mode.is_a?(Prism::NilNode) || (mode.is_a?(Prism::StringNode) && mode.unescaped == "-")
              return "an ERB.new with a trim_mode that is not the literal nil or \"-\""
            end
            nil
          end

          # `ERB` or `::ERB`
          def erb?(node)
            return node.name == :ERB if node.is_a?(Prism::ConstantReadNode)
            node.is_a?(Prism::ConstantPathNode) && node.parent.nil? && node.name == :ERB
          end

          # The names of the locals of the place and the Ruby text of
          # the value of each, or a Skip. path: the nodes from the root
          # down to the `binding`. call: the call that the edit replaces.
          def locals(path, call)
            home = path.rindex { |n| EvalWith::SCOPES.include?(n.class) } || 0
            down = path[home..]
            names = down.select { |n| HOLDERS.include?(n.class) }.flat_map { |n| n.locals.map(&:to_s) }.uniq
            names = names.grep(NAME)
            return [Skip.new("a local with the name #{SRC}"), nil] if names.include?(SRC)
            # A write runs ahead of the binding when its place is before
            # the end of the call (place).
            finish = place(down.take_while { |n| !n.equal?(call) }, call.location.end_offset)
            values = names.map do |name|
              return [Skip.new("the parameter #{name} of a block around it"), nil] if name.match?(NUMBERED)
              return [Skip.new("the local #{name}, whose name is a reserved word"), nil] if RESERVED.include?(name)
              places = writes_of(down, name)
              writes = places.map(&:first)
              method = writes.find { |w| method?(w) }
              return [Skip.new("the local #{name} that is a Method of the compiled part"), nil] if method
              ahead = places.any? { |_, place| (place <=> finish).negative? }
              next name if parameter?(down, name) || ahead
              # CRuby has such a local as nil. A loop, a `retry` or a
              # block that does not have the local as its own can have
              # written it in an earlier run.
              again = down.find { |n| EvalWith.again?(n, name.to_sym) && writes.any? { |w| inside?(w, n) } }
              return [Skip.new("the local #{name} that a loop or a block around it writes after it"), nil] if again
              "nil"
            end
            [names, values]
          end

          # The place of an offset of the text in the order in which Ruby
          # reads the code. Ruby reads the body of a heredoc where the
          # heredoc starts, and the body is after the end of that line
          # in the text. So the place is the start of each heredoc
          # around the offset, from the outer one, and then the offset.
          # above: the nodes around the offset.
          def place(above, offset)
            heredocs = above.select { |n| n.respond_to?(:heredoc?) && n.heredoc? }
            heredocs.map { |n| n.location.start_offset } + [offset]
          end

          # The writes of a local of the place, each with its place
          # (place): the ones whose local is one of a node of down. A
          # block beside the place can have a local of its own with the
          # same name.
          def writes_of(down, name)
            found = []
            EvalWith.writes(down.first, nil) do |w, above|
              next unless w.name.to_s == name && w.respond_to?(:depth)
              holders = above.select { |n| HOLDERS.include?(n.class) }
              holder = holders[-1 - w.depth]
              next unless holder && down.any? { |n| n.equal?(holder) }
              found << [w, place(above, w.location.start_offset)]
            end
            found
          end

          # the local is a parameter of a node on the way to the place
          def parameter?(down, name)
            down.any? do |n|
              params = n.respond_to?(:parameters) ? n.parameters : nil
              params = params.parameters if params.is_a?(Prism::BlockParametersNode)
              params.is_a?(Prism::ParametersNode) && named(params).include?(name)
            end
          end

          # The names of the parameters under a node. A default value is
          # no parameter: a name in it is a read or a call.
          def named(node)
            node.compact_child_nodes.flat_map do |child|
              case child
              when *PARAMETERS then [child.name.to_s]
              # `(x, *y)`: the splat has the parameter y under it
              when Prism::MultiTargetNode, Prism::SplatNode then named(child)
              else []
              end
            end
          end

          # `x = method(:name)` or `x = obj.method(:name)`. A call of
          # `method` with no argument is a method of the program, such
          # as the one of an HTTP request.
          def method?(write)
            value = write.respond_to?(:value) ? write.value : nil
            value.is_a?(Prism::CallNode) && value.name == :method && !value.arguments.nil?
          end

          def inside?(node, outer)
            node.location.start_offset >= outer.location.start_offset && node.location.end_offset <= outer.location.end_offset
          end
        end
      end
    end
  end
end
