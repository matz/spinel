# program.rb -- the files of a program in a binary.
#
# A binary of `xpin compile`, and an executable of `xpin build
# --executables`, have the main file of a program and each file that it
# requires. The
# files are rows of the table of the binary (tools/embed_gen.rb of the
# kit), under /@fluxpinel/app, with the Ruby files of the libraries beside
# them. The binary reads such a path from the table and never from the
# disk (src/load.c).
#
# The list of the files is from `spinel FILE --dump-load-graph`: a line
# `file N PATH` for each file. The list comes from the requires alone, so
# a file that only an `eval` uses is in it. A library of spinel is not a
# file of the program: the binary has the Ruby files of the libraries on
# its own.

module Fluxpinel
  module Xpin
    class Program
      # the name of the program in the binary: /@fluxpinel/app/...
      APP = "app"
      ROOT = "/@fluxpinel"
      # the directories of the libraries in the binary, for main.c
      DIRS = { "FX_PACKAGES_DIR" => "packages", "FX_BUILTINS_DIR" => "builtins", "FX_LIB_DIR" => "lib" }.freeze

      # the files as real paths, in order
      attr_reader :files
      # the files of the gems of RubyGems that the program requires, as
      # real paths, in order
      attr_reader :gem_files

      # main: the real path of the main file. graph: the text of the load
      # graph of the main file. more: other files for the table, as real
      # paths. dirs: the directories of $LOAD_PATH, as real paths. One
      # that holds a file of the program has a path in the binary too
      # (path), so the directory of the files is not below it.
      # gems: the lib directories of the gems of RubyGems, as real paths.
      # Like a library of spinel, a file of a gem is not a file of the
      # program: the table has the gems on their own (gems.rb).
      def initialize(kit, main, graph, more = [], dirs = [], gems: [])
        @kit = kit
        @main = main
        libraries = [kit.packages, kit.builtins, kit.lib, kit.kernel]
                    .select { |d| File.directory?(d) }.map { |d| File.realpath(d) + "/" } + gems.map { |d| d + "/" }
        found = graph.lines(chomp: true).filter_map { |l| l[/\Afile \d+ (.+)\z/, 1] }
                     .select { |f| File.file?(f) }.map { |f| File.realpath(f) }
        @files = ([main] + found.reject { |f| libraries.any? { |d| f.start_with?(d) } } + more).uniq.sort
        @gem_files = found.select { |f| gems.any? { |d| f.start_with?(d + "/") } }.uniq.sort
        above = dirs.select { |d| @files.any? { |f| f.start_with?(d + "/") } }
        @base = base_of(@files + above.map { |d| File.join(d, ".") })
      end

      # The path in the binary of a file, or of a directory, of the
      # program. nil for a path that is not under the directory of the
      # files. The directory of the files itself is /@fluxpinel/app.
      def path(file)
        return nil unless (file + "/").start_with?(@base)
        rest = (file + "/").delete_prefix(@base).chomp("/")
        rest.empty? ? "#{ROOT}/#{APP}" : "#{ROOT}/#{APP}/#{rest}"
      end

      # the path of the main file in the binary
      def main
        path(@main)
      end

      # the arguments of tools/embed_gen.rb for the table of the binary
      def table
        ["packages=#{@kit.packages}", "builtins=#{@kit.builtins}", "lib=#{@kit.lib}",
         "--file", *@files.flat_map { |f| ["#{APP}/#{f.delete_prefix(@base)}", f] }]
      end

      # The flags of the C compiler for main.c, after the flags of the
      # kit: the paths of the libraries are those of the table, so the
      # binary reads no file of the kit and has no build kit of its own.
      # name is the path of the main file as the user gave it: $0 and the
      # __FILE__ of that file. native: the program is the native part of
      # the binary, so the interpreter has no main file to run.
      def defines(name, native: false)
        [*DIRS.flat_map { |macro, dir| ["-U#{macro}", define(macro, "#{ROOT}/#{dir}")] },
         "-UFX_KIT_CONF", "-DFX_EMBED", *(native ? [] : [define("FX_PROGRAM", main)]), define("FX_PROGRAM_NAME", name)]
      end

      private

      # the directory that holds each file, with its last /. A directory
      # is in the list as the path of its "." entry.
      def base_of(files)
        dir = File.dirname(files.first)
        dir = File.dirname(dir) until dir == "/" || files.all? { |f| f.start_with?(dir + "/") }
        dir == "/" ? dir : dir + "/"
      end

      # -DNAME="text", for the shell
      def define(name, text)
        "-D#{name}=#{text.inspect}".shellescape
      end
    end
  end
end
