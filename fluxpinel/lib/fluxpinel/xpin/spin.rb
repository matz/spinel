# spin.rb -- xpin init and xpin add: the commands of spin on spin.toml.
#
# The spin of the build kit does the work, so the file and the lock are
# those of spin. Its messages go to the terminal as they are.
#
#   xpin init            `spin init` writes spin.toml. xpin adds the
#                        settings of [fluxpinel] as comments: a project
#                        with no setting runs in the interpreter.
#   xpin add NAME ...    `spin add NAME ...` adds the package to
#                        [dependencies] and locks it. The options are
#                        those of spin (--version, --git, --ref, --path,
#                        --features).

module Fluxpinel
  module Xpin
    class Spin
      SETTINGS = <<~TOML

        # The settings of Fluxpinel (xpin). With no setting, the interpreter
        # runs the program. Take the `#` off a line to use it.
        # [fluxpinel]
        # native_root = "lib/native.rb"  # the file where the native part starts: spinel compiles it
        # main = "App.main"              # a native program starts at this method
        # on_stale = "interpret"         # or "build", "ask": what xpin run does with an old native part
        # notice = "on"                  # or "off": xpin run tells what it does
      TOML

      def initialize(prog, kit, root)
        @prog = prog
        @kit = kit
        @root = root
        @toml = File.join(root, "spin.toml")
      end

      def init(args)
        raise Failure, "init takes no argument" unless args.empty?
        raise Failure, "#{@toml} is there already" if File.exist?(@toml)
        return 1 unless system(@kit.spin, "init", chdir: @root)
        File.write(@toml, SETTINGS, mode: "a")
        0
      end

      def add(args)
        raise Failure, "no spin.toml in #{@root} (#{@prog} init writes one)" unless File.file?(@toml)
        raise Failure, "add takes the name of a package: #{@prog} add NAME [OPTION...]" if args.empty?
        system(@kit.spin, "add", *args, chdir: @root) ? 0 : 1
      end
    end
  end
end
