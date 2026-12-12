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
require_relative "select/stage"

module Fluxpinel
  module Xpin
    module Select
      # the runs of spinel at most
      ROUNDS = 8

      # A place that the interpreter runs. file: the real path of the
      # file. what: the name of the place ("load").
      Part = Struct.new(:file, :line, :what)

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
        ROUNDS.times do
          said = yield stage.dir
          return Selection.new(parts.uniq.sort_by(&:to_a), nil) if said.ok?
          return none("spinel fails on the program as a library") if said.failure?
          added, reason = round(stage, said.list)
          return none(reason) if reason
          parts.concat(added)
        end
        none("spinel refuses a place after #{ROUNDS} runs")
      end

      # One round: the edits of each refusal go in the stage. It answers
      # the parts of the edits, or the reason for no choice.
      def self.round(stage, refusals)
        edits = Hash.new { |h, k| h[k] = [] }
        # one parse of a file for the refusals of the round
        parsed = Hash.new { |h, file| h[file] = Locate.new(stage.text(file)) }
        refusals.each do |refusal|
          rule = Rules.for(refusal)
          return [nil, "no rule for #{refusal.place}: #{refusal.why}"] if rule.nil?
          file = stage.original(refusal.file)
          return [nil, "#{refusal.place} is not in a file of the program"] if file.nil?
          source = stage.text(file)
          found = parsed[file].nodes(refusal).filter_map { |node| rule.rewrite(node, source) }
          return [nil, "the rewrite does not find the #{refusal.name} of #{refusal.place}"] if found.empty?
          # The refusal has no column. One of the nodes can be a call that
          # spinel compiles (a method of the program with that name), and
          # its rewrite changes what the program does.
          if found.size > 1
            return [nil, "#{refusal.place} has #{found.size} calls of #{refusal.name}, " \
                         "and spinel does not tell which one it refuses"]
          end
          edit = found.first
          return [nil, "#{refusal.place}: #{edit.reason}"] if edit.is_a?(Skip)
          edits[file] << [edit, refusal.line]
        end
        parts = edits.flat_map do |file, pairs|
          kept = stage.apply(file, pairs.map(&:first).uniq)
          pairs.select { |edit, _| kept.include?(edit) }.map { |edit, line| Part.new(file, line, edit.what) }
        end
        [parts, nil]
      end
    end
  end
end
