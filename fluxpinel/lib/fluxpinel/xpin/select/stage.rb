# stage.rb -- the directory where spinel reads the rewritten program.
#
# The rewrite changes no file of the user. spinel reads the program from
# a directory of the build that has each file of the program at its path
# from the directory of the user:
#
# - a file that the rewrite changes is a copy with the changes (copy.rb)
# - a file that requires a copy is a copy too: spinel resolves a
#   require_relative from the real path of the file that has it, so only a
#   copy leads to a copy
# - any other file is a link to the file of the user: spinel follows the
#   link, and the file keeps its path in `__FILE__`, in `__dir__` and in
#   a backtrace
#
# The main file is a copy from the start. A copy has the lines of its
# file, and `__FILE__` and `__dir__` of its file (copy.rb). The two stay
# in a require that spinel resolves when it compiles, so that the path of
# the require names the file of this directory (resolved_of). A backtrace
# names a copy that is not the main file by its path in this directory:
# spinel has no option that gives a file another name.
#
# Each file of the program is under the directory of the user: a file
# outside has no path here (outside).
#
# A file of a gem of RubyGems is the one exception. The directory of a
# gem GEM-VERSION is `.gems/GEM-VERSION` here, and spinel takes the lib
# directories of this directory with -I (options). A require of a name
# of a gem thus finds the file of the stage, which can be a copy.

require "fileutils"
require_relative "copy"
require_relative "edit"

module Fluxpinel
  module Xpin
    module Select
      class Stage
        # where spinel runs: the directory of the user, in the stage
        attr_reader :dir
        # the files of the program
        attr_reader :files

        # dir: an empty directory. root: the directory of the user. main:
        # the main file. files: the files of the program (Program#files).
        # root, main and files are real paths. graph: the text of the load
        # graph of the main file (`spinel FILE --dump-load-graph`).
        # gems: the lib directories of the gems of RubyGems, as real
        # paths. files has the files of the gems too.
        def initialize(dir, root, main, files, graph, gems: [])
          @dir = File.realpath(dir)
          @root = root
          @main = main
          @files = files
          @gems = gems.map { |lib| File.dirname(lib) }
          @requirers = requirers_of(graph)
          @resolved = resolved_of(graph)
          @text = {}
        end

        # the name of the gems in the stage
        GEMS = ".gems"

        # the first file of the program that is not under the directory
        # of the user, or nil. A file of a gem is no such file.
        def outside
          @files.find { |f| !f.start_with?(@root + "/") && gem_of(f).nil? }
        end

        # the first file of the user at a path that the stage gives the
        # gems, or nil
        def taken
          return nil if @gems.empty?
          @files.find { |f| f.start_with?(File.join(@root, GEMS) + "/") && gem_of(f).nil? }
        end

        # the arguments of spinel for the lib directories of the gems
        def options
          @gems.flat_map { |home| ["-I", File.join(@dir, GEMS, File.basename(home), "lib")] }
        end

        # Makes the directory: the main file as a copy, and a link for
        # each other file.
        def build
          @files.each do |f|
            FileUtils.mkdir_p(File.dirname(path(f)))
            File.symlink(f, path(f))
          end
          copy(@main)
        end

        # the file is the main file
        def main?(file) = file == @main

        # a file of the program as the user names it, for a reason
        def label(file) = file.delete_prefix(@root + "/")

        # the path of a file of the program in the stage
        def path(file)
          home = gem_of(file)
          return File.join(@dir, GEMS, File.basename(home), file.delete_prefix(home + "/")) if home
          File.join(@dir, file.delete_prefix(@root + "/"))
        end

        # The file of the program that spinel names in a run here: a path
        # from the stage for a copy, and the real path for a link. nil for
        # a file that is not one of the program.
        def original(name)
          at = File.expand_path(name, @dir)
          staged = File.join(@dir, GEMS) + "/"
          if at.start_with?(staged)
            home = @gems.find { |h| at.start_with?(staged + File.basename(h) + "/") }
            at = File.join(home, at.delete_prefix(staged + File.basename(home) + "/")) if home
          elsif at.start_with?(@dir + "/")
            at = File.join(@root, at.delete_prefix(@dir + "/"))
          end
          @files.include?(at) ? at : nil
        end

        # The text of the copy of a file of the program. The file becomes
        # a copy first, with each file that requires it. An edit of the
        # file has the bytes of this text: a copy does not have the bytes
        # of the file of the user (copy.rb).
        def text(file)
          [file, *@requirers.fetch(file, [])].each { |f| copy(f) unless @text.key?(f) }
          @text[file]
        end

        # Applies the edits to the copy of a file. The edits have the
        # bytes of its text. It answers the edits that went in.
        def apply(file, edits)
          out, kept = Edits.apply(text(file), edits)
          write(file, out)
          kept
        end

        # the files that are copies, in order
        def copies
          @text.keys.sort
        end

        private

        # the directory of the gem of a file, or nil. A gem under the
        # directory of the user (a vendored one) is a gem too.
        def gem_of(file)
          @gems.find { |home| file.start_with?(home + "/") }
        end

        def copy(file)
          write(file, Copy.text(File.binread(file), file, file == @main, @resolved.fetch(file, [])))
        end

        # For each file, the lines with a require that spinel resolves to
        # a file when it compiles: the sites of the graph whose target is
        # a number. A require of a path that the program makes when it
        # runs is a site with the name "(computed)". A site has a line
        # and no column, and the sites are not in the order of the
        # source. A line with a site of each kind is thus no such line:
        # the argument of its computed require runs with the paths of
        # the file of the user.
        def resolved_of(graph) = self.class.resolved(graph)

        # the same, for a caller with no stage: an autoload that spinel
        # resolves is such a site too
        def self.resolved(graph)
          paths = {}
          lines = Hash.new { |h, k| h[k] = [] }
          computed = Hash.new { |h, k| h[k] = [] }
          graph.each_line(chomp: true) do |line|
            if (m = line.match(/\Afile (\d+) (.+)\z/))
              paths[m[1]] = File.file?(m[2]) ? File.realpath(m[2]) : m[2]
            elsif (m = line.match(/\Asite (\d+):(\d+) \S+ "\(computed\)" -> /))
              computed[m[1]] << m[2].to_i
            elsif (m = line.match(/\Asite (\d+):(\d+) .* -> \d+\z/))
              lines[m[1]] << m[2].to_i
            end
          end
          lines.to_h { |n, at| [paths[n], at - computed[n]] }
        end

        # A new file takes the place of the link, so the file of the user
        # stays as it is.
        def write(file, text)
          @text[file] = text
          File.delete(path(file)) if File.symlink?(path(file))
          File.binwrite(path(file), text)
        end

        # For each file, each file that requires it, directly or through
        # other files. The graph has a line `file N PATH` for each file,
        # and a line `site F:L TEXT -> T` for a require of file T in file
        # F.
        def requirers_of(graph)
          paths = {}
          direct = Hash.new { |h, k| h[k] = [] }
          graph.each_line(chomp: true) do |line|
            if (m = line.match(/\Afile (\d+) (.+)\z/))
              paths[m[1]] = File.file?(m[2]) ? File.realpath(m[2]) : m[2]
            elsif (m = line.match(/\Asite (\d+):\d+ .* -> (\d+)\z/))
              direct[m[2]] << m[1]
            end
          end
          all = {}
          paths.each_key do |n|
            seen = []
            todo = direct[n].dup
            until todo.empty?
              f = todo.shift
              next if seen.include?(f)
              seen << f
              todo.concat(direct[f])
            end
            all[paths[n]] = seen.map { |f| paths[f] }.select { |f| @files.include?(f) }
          end
          all
        end
      end
    end
  end
end
