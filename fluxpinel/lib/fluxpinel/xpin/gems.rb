# gems.rb -- the gems of RubyGems of a program, for `xpin compile`.
#
# A program requires a gem by a name that spinel does not resolve: the
# load graph of the program (`spinel FILE --dump-load-graph`) has the line
# `require "NAME" -> unresolved` for it. This file finds the lib directory
# of the gem, as the interpreter does at a require (src/load.c):
#
#   - The directories of the gems are those of GEM_HOME and GEM_PATH. With
#     neither, the ruby of PATH tells its own.
#   - The gem of a name is a directory ROOT/gems/GEM-VERSION that has
#     lib/NAME.rb. With the file in two versions, the newer one is taken.
#   - No gemspec, no Gemfile and no Gemfile.lock is read.
#
# spinel takes each directory with -I, and the graph then has the files of
# the gem and the next names that are unresolved: the gems that the gem
# requires. The search goes on until a run finds no new directory.
#
# A gem can load a file by a path that it makes when it runs:
#
#   autoload name, File.join(dir, name.downcase)
#
# spinel compiles such a line, and the binary then fails at that line: a
# binary of spinel alone runs no Ruby file. The interpreter loads the
# file.
#
# A gem can also read a file of its own by a path from its place on the
# disk:
#
#   File.read(File.join(__dir__, "../data/words.txt"))
#
# A binary of spinel alone reads that path of the machine of the build,
# and fails on a machine with no such gem.
#
# So `deferred` names each such line, and a program that has one becomes a
# binary in which the interpreter runs all of the program. The table of
# the binary has each file of the directories of the gems (`pairs`), as
# the path is not known before the run, and __dir__ is then a path of the
# table.
#
# With --select, the interpreter runs only the autoload and the reads of
# its constants (select.rb), and spinel compiles the rest of the gem. The
# compiled part then reads its own place as a path of the machine of the
# build, and the command tells it (compile.rb).

require "prism"
require "shellwords"

module Fluxpinel
  module Xpin
    class Gems
      # A place in a gem that needs the files of the gem at the run: the
      # file, its line and what the line is. autoload: the place is an
      # autoload, and not a read of the place of the file.
      Place = Struct.new(:file, :line, :what, :autoload)
      # the name of the gems in the binary: /@fluxpinel/gems/...
      DIR = "gems"

      # the lib directories of the gems, as real paths, in the order that
      # the search found them
      attr_reader :dirs

      # spinel: the command of the kit. root: the directory of the user.
      # file: the main file, as the user gave it.
      def initialize(spinel, root, file)
        @spinel = spinel
        @root = root
        @file = file
        @dirs = []
        search
      end

      def any? = !@dirs.empty?

      # The lock that the interpreter takes the versions from for this
      # program (lib/bundler/setup.rb), or nil: the program requires
      # bundler/setup, and there is a lock. A binary does not read it.
      def unread_lock
        return nil unless @setup
        gemfile = ENV["BUNDLE_GEMFILE"].to_s
        if gemfile.empty?
          dir = File.expand_path(@root)
          loop do
            gemfile = ["gems.rb", "Gemfile"].map { |name| File.join(dir, name) }.find { |file| File.file?(file) }
            break if gemfile || dir == File.dirname(dir)
            dir = File.dirname(dir)
          end
          return nil unless gemfile
        end
        gemfile = File.expand_path(gemfile, @root)
        lock = ENV["BUNDLE_LOCKFILE"].to_s
        lock = File.basename(gemfile) == "gems.rb" ? gemfile.sub(/rb\z/, "locked") : "#{gemfile}.lock" if lock.empty?
        File.file?(File.expand_path(lock, @root)) ? lock : nil
      end

      # the arguments of spinel for the directories
      def options
        @dirs.flat_map { |d| ["-I", d] }
      end

      # The arguments of tools/embed_gen.rb for the files of the gems,
      # after its --file: each file of the directory of a gem, under
      # /@fluxpinel/gems/GEM-VERSION. A gem reads a file of its own by a
      # path from __dir__ (a data file beside lib), so the table keeps the
      # directory of the gem as it is.
      def pairs
        @dirs.flat_map do |lib|
          home = File.dirname(lib)
          Dir.glob("**/*", base: home).sort.filter_map do |rel|
            file = File.join(home, rel)
            ["#{DIR}/#{File.basename(home)}/#{rel}", file] if File.file?(file)
          end.flatten
        end
      end

      # the lib directories in the binary, for its $LOAD_PATH
      def load_path
        @dirs.map { |lib| "#{Program::ROOT}/#{DIR}/#{File.basename(File.dirname(lib))}/lib" }
      end

      # the directories of the gems (the one above each lib directory)
      def homes
        @dirs.map { |lib| File.dirname(lib) }
      end

      # the path in the binary of a file of a gem, or nil for any other
      # file
      def path(file)
        home = homes.find { |h| file.start_with?(h + "/") }
        home && "#{Program::ROOT}/#{DIR}/#{File.basename(home)}/#{file.delete_prefix(home + '/')}"
      end

      # each Ruby file of the lib directories, as a real path
      def ruby_files
        @dirs.flat_map { |d| Dir.glob(File.join(d, "**", "*.rb")).sort }.map { |f| File.realpath(f) }.uniq
      end

      # The places of the gems that need the files of the gem when the
      # program runs: an autoload whose path is no string literal, and a
      # read of the place of the file (__dir__, __FILE__). A file that
      # Prism does not parse has none.
      def deferred
        @dirs.flat_map { |d| Dir.glob(File.join(d, "**", "*.rb")).sort }.flat_map do |file|
          result = Prism.parse(File.read(file))
          result.errors.empty? ? places(result.value, file).sort_by(&:line) : []
        end
      end

      private

      # the require paths for Fluxpinel's bundler/setup
      BUNDLER_SETUP = %w[bundler/setup bundler/setup.rb].freeze

      def search
        loop do
          names = unresolved
          @setup ||= names.any? { |name| BUNDLER_SETUP.include?(name) }
          # (bundler/setup is Fluxpinel's own, not the one of the gem bundler)
          found = (names - BUNDLER_SETUP).filter_map { |name| lib_of(name) }.uniq - @dirs
          break if found.empty?
          @dirs.concat(found)
        end
      end

      # the names of the requires that spinel does not resolve
      def unresolved
        line = [@spinel, @file, "--dump-load-graph", *options].shelljoin
        graph = IO.popen("cd #{@root.shellescape} && #{line} 2>/dev/null", &:read)
        graph.lines(chomp: true).filter_map { |l| l[/\Asite \d+:\d+ require "(.+)" -> unresolved\z/, 1] }.uniq
      end

      # the lib directory of the gem that has the file of a name, or nil
      def lib_of(name)
        return nil if name.start_with?("/", ".")
        file = name.end_with?(".rb") ? name : "#{name}.rb"
        best = nil
        roots.each do |root|
          Dir.glob(File.join(root, "gems", "*", "lib")).each do |lib|
            next unless File.file?(File.join(lib, file))
            best = lib if best.nil? || newer?(version(lib), version(best))
          end
        end
        best && File.realpath(best)
      end

      def roots
        @roots ||= begin
          named = [ENV["GEM_HOME"], ENV["GEM_PATH"]].compact.reject(&:empty?)
          text = named.empty? ? IO.popen("ruby -e \"print Gem.path.join(File::PATH_SEPARATOR)\" 2>/dev/null", &:read) : named.join(File::PATH_SEPARATOR)
          text.split(File::PATH_SEPARATOR).reject(&:empty?).select { |d| File.directory?(d) }
        end
      end

      # The numbers of the version of a gem directory, from the path of
      # its lib directory: what follows the first "-" before a digit, up
      # to a platform ("ffi-1.17.0-arm64-darwin-23"). A part that is no
      # number (a prerelease) is below each number.
      def version(lib)
        base = File.basename(File.dirname(lib))
        text = base[/-(\d.*)\z/m, 1].to_s.split("-").first.to_s
        text.split(".").map { |part| part.match?(/\A\d/) ? part.to_i : -1 }
      end

      # a part that a version does not have is 0: 1.2 is 1.2.0
      def newer?(a, b)
        size = [a.size, b.size].max
        ((a + [0] * (size - a.size)) <=> (b + [0] * (size - b.size))) > 0
      end

      AUTOLOAD = "the gem loads a file by a path that it makes when it runs (autoload)"
      OWN_PLACE = "the gem reads its own place on the disk"

      def places(node, file, found = [])
        line = node.location.start_line
        if node.is_a?(Prism::CallNode) && node.name == :autoload
          args = node.arguments&.arguments || []
          found << Place.new(file, line, AUTOLOAD, true) unless args.size == 2 && args[1].is_a?(Prism::StringNode)
        elsif node.is_a?(Prism::CallNode) && node.name == :__dir__ && node.receiver.nil?
          found << Place.new(file, line, "#{OWN_PLACE} (__dir__)", false)
        elsif node.is_a?(Prism::SourceFileNode)
          found << Place.new(file, line, "#{OWN_PLACE} (__FILE__)", false)
        end
        node.compact_child_nodes.each { |child| places(child, file, found) }
        found
      end
    end
  end
end
