# flags.rb -- the line that `spin flags` prints for a project.
#
#   --strict-require -I DIR ... [--rbs DIR] --link WORD ...
#
# The -I directories are those of the packages of [dependencies], then the
# project. Each --link is an input of the link: an object of the C code of
# a package, a library (-lname) or a directory of libraries (-Ldir).

require "shellwords"

module Fluxpinel
  module Xpin
    class Flags
      # the line as spin prints it, for the command line of spinel
      attr_reader :text
      # the -I directories
      attr_reader :dirs
      # the inputs of the link
      attr_reader :links

      # threads: the build has threads. spin compiles each C file of a
      # package to x.o and to x_mt.o, and names x.o; a build with threads
      # links x_mt.o.
      def initialize(text, threads)
        @text = text.strip
        @dirs = []
        @links = []
        words = @text.shellsplit
        words.each_with_index do |word, i|
          value = words[i + 1]
          next if value.nil?
          if word == "-I"
            @dirs << value
          elsif word == "--link"
            @links << (threads ? threaded(value) : value)
          end
        end
      end

      private

      def threaded(link)
        return link unless link.end_with?(".o")
        mt = link.delete_suffix(".o") + "_mt.o"
        File.file?(mt) ? mt : link
      end
    end
  end
end
