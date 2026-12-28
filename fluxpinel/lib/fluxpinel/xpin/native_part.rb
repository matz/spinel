# native_part.rb -- the native part of a binary: the C file that spinel
# writes for a library (the kernel of docs/design.md, section 3.6), and
# what the build reads from it.
#
# `xpin build` compiles the file of `native_root` to such a C file, and
# `xpin compile --select` the program itself. The two builds make the same
# files from it for the C compiler:
#
#   kernel_defines.h   the defines of the C file before its include of
#                      spinel_rt.h, for kernel_prelude.h of the kit
#   entries.c          the wrappers of the entries (tools/entry_gen.rb)
#   ivars.c            the boxes of the ivars (tools/ivar_gen.rb)
#   sources.c          the list of the native files, for the require of
#                      the interpreter (src/load.c, FX_KERNEL_SOURCES)

require "shellwords"

module Fluxpinel
  module Xpin
    module NativePart
      INIT = "fx_kernel_init"

      # the table of the methods of each class
      ALL = "all"

      # The options of spinel for the C file of a library, after the
      # source and `-c -o FILE`. classes: the classes of the table of the
      # methods that the interpreter calls, as spinel takes them.
      def self.options(kit, classes = ALL)
        ["--force", "--int-overflow", kit.overflow, "-I", kit.kernel, "--ext-init", INIT, "--ext-class", classes]
      end

      # the defines of the C file before its include of spinel_rt.h
      def self.defines(kernel)
        head = kernel.lines.take_while { |l| !l.start_with?('#include "spinel_rt.h"') }
        head.grep(/\A#define/).join
      end

      # the libraries that the C file binds (ffi_lib): spinel names each
      # one in a comment
      def self.links(kernel)
        kernel.scan(%r{^/\* SPINEL_LINK: (.*) \*/$}).flatten.uniq.sort.join(" ")
      end

      # the source files of the C file, as its #line directives name them
      def self.names(kernel)
        kernel.scan(/^#line \d+ "([^"<]*)"/).flatten.uniq
      end

      # sources.c: the list of the native files, and the directories of
      # the packages
      def self.sources_text(files, dirs)
        rows = files.map { |f| "  #{f.inspect},\n" }
        path = dirs.empty? ? "" : "#define FX_XPIN_LOAD_PATH #{dirs.join(File::PATH_SEPARATOR).inspect}\n"
        "#define FX_KERNEL_SOURCES 1\n#{path}static const char *const fx_kernel_sources[] = {\n#{rows.join}  0\n};\n"
      end

      # The flags of the C compiler that put the native part in the
      # binary. work has the C file and the files from it. main: the
      # entry that the binary calls, or nil. program: the top level of
      # the native part is the program, and the binary calls no entry.
      def self.cc(kit, work, main: nil, program: false)
        src = kit.src.shellescape
        work = work.shellescape
        start = if program then ["'-DFX_KERNEL_MAIN=\"\"'", "-DFX_KERNEL_PROGRAM"]
                elsif main then ["'-DFX_KERNEL_MAIN=\"#{main}\"'"]
                else []
                end
        ["-DFX_KERNEL=#{INIT}", *start, "-include #{src}/kernel_prelude.h", "-include #{work}/kernel.c",
         "-include #{work}/entries.c", "-include #{work}/ivars.c"]
      end
    end
  end
end
