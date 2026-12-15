# select.rb -- the choice of the places of a program that the interpreter
# runs.
#
# spinel does not compile some places of a program (a load of a path of
# the run is one). The build gives such a place to the interpreter of the
# binary, and spinel compiles the rest. This file is the one entry of the
# choice:
#
#   selection = Select.run(stage) { |dir| ... }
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
require_relative "select/stage"

module Fluxpinel
  module Xpin
    module Select
      # the runs of spinel at most
      ROUNDS = 8

      # A place that the interpreter runs. file: the real path of the
      # file. what: the name of the place ("load"). note: what the user
      # must know of the place, or nil.
      Part = Struct.new(:file, :line, :what, :note)

      class Selection
        attr_reader :parts, :reason

        def initialize(parts, reason)
          @parts = parts
          @reason = reason
        end

        def native? = @reason.nil?
      end

      def self.none(reason) = Selection.new([], reason)

      # stage: the directory of the program, made (Stage#build).
      def self.run(stage)
        parts = []
        first = true
        ROUNDS.times do
          said = yield stage.dir
          return Selection.new(parts.uniq.sort_by(&:to_a), nil) if said.ok?
          return none("spinel fails on the program as a library") if said.failure?
          added, reason = round(stage, said.list, first)
          return none(reason) if reason
          parts.concat(added)
          first = false
        end
        none("spinel refuses a place after #{ROUNDS} runs")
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
      # the parts of the edits, or the reason for no choice. The first
      # round has a place for the interpreter, so the program gives its
      # constants too.
      def self.round(stage, refusals, first)
        edits = Hash.new { |h, k| h[k] = [] }
        # one parse of a file for the refusals of the round
        places = Hash.new do |h, file|
          # `__FILE__` of a copy is the path of the stage, but in the
          # main file (copy.rb)
          path = stage.main?(file) ? "__FILE__" : file.inspect
          h[file] = Rules::Place.new(stage.text(file), Locate.new(stage.text(file)), path)
        end
        refusals.each do |refusal|
          rule = Rules.for(refusal)
          return [nil, "no rule for #{refusal.place}: #{refusal.why}"] if rule.nil?
          file = stage.original(refusal.file)
          return [nil, "#{refusal.place} is not in a file of the program"] if file.nil?
          place = places[file]
          kind, name = rule.target(refusal)
          found = place.locate.nodes(refusal.line, kind, name).filter_map { |node| rule.rewrite(node, place) }
          return [nil, "the rewrite does not find the #{name} of #{refusal.place}"] if found.empty?
          # The refusal has no column. One of the nodes can be a call that
          # spinel compiles (a method of the program with that name), and
          # its rewrite changes what the program does.
          if found.size > 1
            return [nil, "#{refusal.place} has #{found.size} calls of #{name}, " \
                         "and spinel does not tell which one it refuses"]
          end
          edit = found.first
          return [nil, "#{refusal.place}: #{edit.reason}"] if edit.is_a?(Skip)
          edits[file] << [edit, refusal.line]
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
