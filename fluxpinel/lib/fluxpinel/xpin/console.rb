# console.rb -- xpin console: IRB with the native part of the project.
#
#   xpin console [-- ARG...]
#
# It decides as `xpin run` does (run.rb), and starts IRB in place of the
# program. ARG is an option of IRB.
#
# - The binary of `xpin build` is up to date: IRB runs in the binary
#   (`--irb`), with the native classes.
# - The binary is old or absent: `on_stale` of [fluxpinel] decides. In the
#   interpreter, IRB starts after the file of `native_root` loads, so the
#   classes of the native part are there as Ruby.
# - A package has C code: the build runs first.

module Fluxpinel
  module Xpin
    class Console < Run
      private

      def subject
        "IRB"
      end

      def program(names)
        raise Failure, "console takes no name: #{@prog} console [-- ARG...]" unless names.empty?
        nil
      end

      def binary(_script, rest)
        start([File.join(@root, Record::BINARY), "--irb", *rest])
      end

      # the options of the interpreter come before --irb, and the
      # arguments of IRB after it
      def interpret(_script, rest, flags)
        cmd = [RbConfig.ruby, *flags.dirs.flat_map { |d| ["-I", d] }]
        cmd.push("-r", File.expand_path(@settings.native_root, @root)) if @settings.native_root
        start(cmd + ["--irb", *rest])
      end
    end
  end
end
