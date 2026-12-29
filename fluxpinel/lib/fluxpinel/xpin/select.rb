# select.rb -- the choice of the places of a program that the interpreter
# runs.
#
# spinel does not compile some places of a program (a load of a path of
# the run is one). The build gives such a place to the interpreter of the
# binary, and spinel compiles the rest. This file is the one entry of the
# choice:
#
#   selection = Select.run(stage) { |dir, classes| ... }
#
# The block runs spinel on the main file in a directory and answers what
# spinel said (Select::Refusals). The answer of the entry is one of two:
#
# - the program that spinel compiled (selection.native?): the stage has
#   its files, and selection.parts lists the places that the interpreter
#   runs
# - no choice, with the reason (selection.reason): the interpreter runs
#   all of the program
#
# The caller knows nothing else of the choice, so another way to choose
# takes the place of this one behind the same entry.
#
# The way of this file is a rewrite of the source. Its parts:
#
#   refusals.rb   what spinel refuses, from its output
#   locate.rb     the nodes of a refusal, with Prism
#   rules.rb      a rule for each kind of place: the node becomes a call
#                 of the interpreter (kernel/fluxpinel.rb of the kit)
#   eval_with.rb  a node as code that the interpreter runs, with the self
#                 and the locals of its place: the tool of a rule
#   consts.rb     the statements that give the constants of the program
#                 to the interpreter
#   undefined.rb  the reads of a constant that the interpreter alone has
#   loaded.rb     the classes that the interpreter alone has
#   table.rb      the classes of the native part that the interpreter
#                 calls
#   stage.rb      the directory where spinel reads the rewritten files
#   run (here)    the rounds: spinel runs again on the rewritten program,
#                 until it refuses no place
#
# spinel is the judge of what it compiles: the rewrite has no list of its
# own. A place with no rule, or one that its rule leaves, ends the choice:
# a program with such a place is one that the interpreter runs.

require_relative "select/refusals"
require_relative "select/locate"
require_relative "select/rules"
require_relative "select/consts"
require_relative "select/undefined"
require_relative "select/loaded"
require_relative "select/stage"
require_relative "select/table"

module Fluxpinel
  module Xpin
    module Select
      # the runs of spinel at most
      ROUNDS = 8

      # A place that the interpreter runs. file: the real path of the
      # file. what: the name of the place ("load"). note: what the user
      # must know of the place, or nil.
      Part = Struct.new(:file, :line, :what, :note)

      # classes: with no choice, the classes of a table with which spinel
      # compiles the program (table.rb), or nil.
      class Selection
        attr_reader :parts, :reason, :classes

        def initialize(parts, reason, classes = nil)
          @parts = parts
          @reason = reason
          @classes = classes
        end

        def native? = @reason.nil?
      end

      # the start of the reason for a refusal with no rule
      NO_RULE = "no rule for "

      def self.none(reason) = Selection.new([], reason)

      # A node that a round gives to its rule. file: the real path of the
      # file. label: the place, for a reason. kind and name: those of the
      # node, for Prism (locate.rb).
      Want = Struct.new(:rule, :file, :line, :label, :kind, :name)

      # stage: the directory of the program, made (Stage#build).
      # autoloads: the lines with an autoload of a path of the run, as
      # pairs of a file of the program and a line. spinel does not refuse
      # such a line, so the choice starts with them. others: the Ruby
      # files that such an autoload can load (loaded.rb). The block takes
      # the directory, and the classes of the table of that run or nil
      # for the table of the build. try: at a refusal with no rule, spinel
      # runs once more with the table of the classes around the places
      # (table.rb), and the answer has those classes when spinel compiles
      # the program so.
      def self.run(stage, autoloads = [], others = [], try: false)
        parts = []
        first = true
        unless autoloads.empty?
          # a class of a file that an autoload can load is one of the
          # interpreter alone, and the compiled part does not use it
          file, line, name = Loaded.read(stage.files, others)
          if file
            return none("#{file}:#{line}: #{name} is a class or a module of a file that the interpreter loads, " \
                        "and the compiled part does not use it")
          end
          wants = autoloads.uniq.map do |file, line|
            Want.new(Rules::AUTOLOAD, file, line, "#{file}:#{line}", *Rules::Autoload::TARGET)
          end
          added, reason = rewrite(stage, wants, first)
          return none(reason) if reason
          parts.concat(added)
          first = false
        end
        ROUNDS.times do
          said = yield stage.dir, nil
          return none(said.table) if !said.ok? && said.table
          return none("spinel fails on the program as a library") if !said.ok? && said.failure?
          # The code of the interpreter can define a constant that the
          # program defines nowhere, so the reads go there. A refusal can
          # come from such a read, and it waits for the next run.
          added, reason = parts.empty? ? [[], nil] : reads(stage, said.undefined)
          return none(reason) if reason
          if added.empty?
            if said.ok?
              # a module that the interpreter alone has is for a file
              # that the interpreter runs, and the program has none
              lone = Rules::Mixin.lone(parts)
              return Selection.new(parts.uniq.sort_by(&:to_a), nil) if lone.nil?
              return none("#{stage.label(lone.file)}:#{lone.line}: the #{lone.what} #{Rules::Mixin::LONE}")
            end
            added, reason = round(stage, said.list, first)
            if reason
              classes = try && reason.start_with?(NO_RULE) ? Table.around(parts) : []
              return none(reason) if classes.empty? || !(yield stage.dir, classes).ok?
              return Selection.new([], reason, classes)
            end
            first = false
          end
          parts.concat(added)
        end
        none("spinel refuses a place after #{ROUNDS} runs")
      end

      # The reads of the constants that spinel finds in no file of the
      # program go to the interpreter (undefined.rb). It answers the parts
      # of the reads, or the reason for no choice.
      def self.reads(stage, names)
        return [[], nil] if names.empty?
        words = names.map { |name| name.split("::").last }
        # a file with no such word stays a link
        files = stage.files.select { |file| words.any? { |word| File.binread(stage.path(file)).include?(word) } }
        files.each do |file|
          plain = Locate.new(File.binread(stage.path(file)))
          name, line = plain.ok? ? Undefined.assigned(plain.root, names) : nil
          next unless name
          return [nil, "#{file}:#{line}: spinel does not keep the constant #{name}, as it does not know the type of its value"]
        end
        parts = []
        files.each do |file|
          text = stage.text(file)
          path = stage.main?(file) ? "__FILE__" : file.inspect
          locate = Locate.new(text)
          next unless locate.ok?
          found = Undefined.edits(Rules::Place.new(text, locate, path), names)
          skip, line = found.find { |edit, _| edit.is_a?(Skip) }
          return [nil, "#{file}:#{line}: #{skip.reason}"] if skip
          next if found.empty?
          kept = stage.apply(file, found.map(&:first))
          found.each { |edit, at| parts << Part.new(file, at, edit.what, edit.note) if kept.include?(edit) }
        end
        [parts, nil]
      end

      # The edits that give the constants of each file to the interpreter
      # (consts.rb). A file with no such edit stays a link.
      def self.consts(stage)
        stage.files.to_h do |file|
          plain = Locate.new(File.binread(file))
          next [file, []] if !plain.ok? || Consts.edits(plain.root).empty?
          # the edits have the bytes of the copy
          [file, Consts.edits(Locate.new(stage.text(file)).root)]
        end
      end

      # One round: the edits of each refusal go in the stage. It answers
      # the parts of the edits, or the reason for no choice.
      def self.round(stage, refusals, first)
        wants = []
        refusals.each do |refusal|
          rule = Rules.for(refusal)
          file = stage.original(refusal.file)
          # spinel names a file of the stage that is a link by its real
          # path: the reason has the file as the user names it
          place = file && refusal.file.start_with?("/") ? "#{stage.label(file)}:#{refusal.line}" : refusal.place
          return [nil, "#{NO_RULE}#{place}: #{refusal.why}"] if rule.nil?
          return [nil, "#{refusal.place} is not in a file of the program"] if file.nil?
          wants << Want.new(rule, file, refusal.line, place, *rule.target(refusal))
        end
        rewrite(stage, wants, first)
      end

      # The edits of the nodes go in the stage. It answers the parts of
      # the edits, or the reason for no choice. The first rewrite has a
      # place for the interpreter, so the program gives its constants
      # too.
      def self.rewrite(stage, wants, first)
        edits = Hash.new { |h, k| h[k] = [] }
        # one parse of a file for the refusals of the round
        places = Hash.new do |h, file|
          # `__FILE__` of a copy is the path of the stage, but in the
          # main file (copy.rb)
          path = stage.main?(file) ? "__FILE__" : file.inspect
          h[file] = Rules::Place.new(stage.text(file), Locate.new(stage.text(file)), path)
        end
        wants.each do |want|
          place = places[want.file]
          found = place.locate.nodes(want.line, want.kind, want.name).filter_map do |node|
            edit = want.rule.rewrite(node, place)
            edit && [node, edit]
          end
          return [nil, "the rewrite does not find the #{want.name} of #{want.label}"] if found.empty?
          # The place has no column. One of the nodes can be a call that
          # spinel compiles (a method of the program with that name), and
          # its rewrite changes what the program does.
          if found.size > 1
            return [nil, "#{want.label} has #{found.size} calls of #{want.name}, " \
                         "and spinel does not tell which one it refuses"]
          end
          node, edit = found.first
          return [nil, "#{want.label}: #{edit.reason}"] if edit.is_a?(Skip)
          edits[want.file] << [edit, want.line]
          # the nodes that change with the node (rules.rb)
          next unless want.rule.respond_to?(:also)
          want.rule.also(node, place).each do |more, line|
            if more.is_a?(Skip)
              edit.note = [edit.note, "the send of line #{line} stays compiled: #{more.reason}"].compact.join("; ")
            else
              edits[want.file] << [more, line]
            end
          end
        end
        given = first ? consts(stage) : {}
        parts = (edits.keys | given.keys).flat_map do |file|
          pairs = edits.fetch(file, [])
          more = given.fetch(file, [])
          next [] if pairs.empty? && more.empty?
          kept = stage.apply(file, (pairs.map(&:first) + more).uniq)
          pairs.select { |edit, _| kept.include?(edit) }.map { |edit, line| Part.new(file, line, edit.what, edit.note) }
        end
        [parts, nil]
      end
    end
  end
end
