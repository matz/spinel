# irb_libs.rb -- the libraries of IRB in a binary.
#
# `xpin compile --with-irb` puts IRB in the binary. IRB and the libraries
# that it needs are Ruby files of the kit (`irb_libs` of kit.conf, the
# directory that `make libs` fills): irb, reline, prism, rdoc and
# did_you_mean. The files are rows of the table of the binary
# (tools/embed_gen.rb of the kit), under /@fluxpinel/libs, in the layout
# of the directory of the kit:
#
#   /@fluxpinel/libs/NAME/lib/...       each Ruby file of a library
#   /@fluxpinel/libs/prism/include/...  the C headers of prism
#
# The Ruby library of prism reads the headers when it loads: it takes the
# types of the C functions from them (prism/ffi.rb). The binary reads
# them from the table, as a method of File reads a path of the table
# (src/file.c).

module Fluxpinel
  module Xpin
    class IrbLibs
      # the libraries, in the order of $LOAD_PATH (IRB_GEMS of the Makefile)
      NAMES = %w[irb reline prism rdoc did_you_mean].freeze
      # the directory in the binary: /@fluxpinel/libs
      DIR = "libs"

      def initialize(kit)
        @dir = kit.irb_libs
        missing = NAMES.reject { |name| File.directory?(File.join(@dir, name, "lib")) }
        return if missing.empty?
        raise Failure, "this Fluxpinel has no #{missing.join(', ')} for IRB (#{@dir}): " \
                       "run `make libs` in the directory of Fluxpinel"
      end

      # The files for the table of the binary, as the pairs of PATH and
      # FILE that follow --file of tools/embed_gen.rb.
      def pairs
        ruby = NAMES.flat_map { |name| files("#{name}/lib", "**/*.rb") }
        (ruby + files("prism/include", "**/*.h")).flat_map { |rel| ["#{DIR}/#{rel}", File.join(@dir, rel)] }
      end

      # The flag of the C compiler for main.c: the lib directories in the
      # binary, for the end of $LOAD_PATH.
      def define
        dirs = NAMES.map { |name| "#{Program::ROOT}/#{DIR}/#{name}/lib" }
        "-DFX_IRB_LIBS=#{dirs.join(File::PATH_SEPARATOR).inspect}".shellescape
      end

      private

      # the files of a directory of the kit that match, as paths from the
      # directory of the libraries
      def files(sub, pattern)
        Dir.glob(pattern, base: File.join(@dir, sub)).sort.map { |rel| "#{sub}/#{rel}" }
      end
    end
  end
end
